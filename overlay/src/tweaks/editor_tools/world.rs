//! Radar beams, what they should pick up, and the flight of shells, on spawned vehicles in the world. Everything here only reads, and only through
//! `ReadProcessMemory`, so a vehicle that despawns halfway costs a frame instead of the game.

use std::{
    collections::{HashMap, HashSet},
    mem::{size_of, MaybeUninit},
    time::{Duration, Instant},
};

use winapi::um::{
    libloaderapi::GetModuleHandleA, memoryapi::ReadProcessMemory, processthreadsapi::GetCurrentProcess,
};

use super::flight::dot;
use super::game::{self, Mat4, Radar, Sweep, View, VOXEL};
use super::transform_capture::Ring;
use super::weapons::{self, Tables, Weapon};

const KERNEL: usize = 0xDD_2350;
const KERNEL_IN_APP: usize = 0x5E58;
const APP_STATE: usize = 0xA808;
const STATE_VEHICLES: usize = 0x12060 + 0x4D48;
const STATE_SIMULATION: usize = 0xC_E338;
const SIMULATION_VTABLE: usize = 0xBD_08B8;
const SIMULATION_CAMERA: usize = 0x17A0;
const CAMERA_VTABLE: usize = 0xC7_6F58;

const ENTRY_VEHICLE: u32 = 5;
const ENTRY_ID: usize = 4;
const VEHICLE_NAME: usize = 0x2C8;
const BODY_COMPONENTS: usize = 0x398;
const BODY_BOUNDS: usize = 0x2F0; // metres, doubles: lowest corner, highest corner
const BODY_PHYSICS: usize = 0x6C0;
const PHYSICS_MASS: usize = 0x08;
const PHYSICS_CENTER: usize = 0x78;
const PHYSICS_SPEED: usize = 0x98;
/// The composite a radar puts out: which slots are taken, then 4 numbers for each slot.
const RADAR_COMPOSITE: usize = 0x220;
const RADAR_SLOTS: usize = 8;
const RADAR_REACH: usize = 0x470; // metres, as the game tests it
const RADAR_FOUND: usize = 0x478; // what the last scan found, 64 bytes each
const RADAR_ENTRY: usize = 0x40;
/// Weaker echoes are dropped by the game.
const WEAKEST: f64 = 0.025;
/// A target is worked out this often. In between only its box moves.
const LOOK: Duration = Duration::from_millis(150);
const COMPONENT_NAME: usize = 0xA8;
const COMPONENT_POSITION: usize = 0x18;
const COMPONENT_MATRIX: usize = 0x30;
const COMPONENT_DEFINITION: usize = 0x58;

/// On somebody else's server only this close: the drawing shows how a radar is aimed, it is no way
/// to spot other players' vehicles.
const NEARBY: f64 = 100.;
/// Where the scene of the running world starts, seen from its list of loaded vehicles.
const SCENE_VEHICLES: usize = 0x4D48;
/// Squared and plain distances: load below, unload beyond, and three more for the land.
const SCENE_LOADING: usize = 0x50;
/// Every vehicle of the world, loaded or not.
const SCENE_ENTITIES: usize = 0x30;
const ENTITY_ID: usize = 0x04;
const ENTITY_KIND: usize = 0x0C;
const ENTITY_TRANSFORM: usize = 0x10;
const ENTITY_AUTHORS: usize = 0xA8;
const ENTITY_PLAYER_MADE: usize = 0xD1;
const ENTITY_LOADED: usize = 0xE0;
const PLAYER_STEAM: usize = 0x250;
const AUTHOR: usize = 0x18;
/// The game's settings, and the one for endless batteries in them.
#[cfg(not(feature = "selftest"))]
const SETTINGS: usize = 0xDD_A8B0;
#[cfg(feature = "selftest")]
const SETTINGS: usize = 0xB2_7AF0; // of the server, which the self test runs in
const ENDLESS_BATTERIES: usize = 0x33;
const TREE_DISTANCES: usize = 0x1_2060 + 0xB_AFD0;
const APPLICATION_DATA_VTABLE: usize = 0xBC_3170;
const DATA_PLAYERS: usize = 0x410;
const DATA_ME: usize = 0x470;
const PLAYER_PEER: usize = 0x178;
const PLAYER_NAME: usize = 0x180;
const SCENE_MARKS: usize = 0x6030; // what a server tells its players about vehicles from workbenches
const MARK_ID: usize = 0x5C;
const MARK_AUTHOR: usize = 0xE0;
const RESCAN: Duration = Duration::from_secs(5);

pub(in crate::tweaks) fn peek<T: Copy>(address: usize) -> Option<T> {
    let mut value = MaybeUninit::<T>::uninit();
    let mut done = 0;
    let ok = unsafe {
        ReadProcessMemory(
            GetCurrentProcess(),
            address as _,
            value.as_mut_ptr().cast(),
            size_of::<T>(),
            &mut done,
        )
    };
    (ok != 0 && done == size_of::<T>()).then(|| unsafe { value.assume_init() })
}

/// Copies a whole block. False when any of it can't be read.
pub(super) fn copy(address: usize, into: &mut [u8]) -> bool {
    let mut done = 0;
    let ok = unsafe {
        ReadProcessMemory(GetCurrentProcess(), address as _, into.as_mut_ptr().cast(), into.len(), &mut done)
    };
    ok != 0 && done == into.len()
}

fn application() -> Option<usize> {
    let base = unsafe { GetModuleHandleA(std::ptr::null()) } as usize;
    peek::<usize>(base + KERNEL)?.checked_sub(KERNEL_IN_APP)
}

/// The running world, not the menu or the vehicle editor.
fn running() -> Option<(usize, usize)> {
    let base = unsafe { GetModuleHandleA(std::ptr::null()) } as usize;
    let state = peek::<usize>(application()? + APP_STATE)?;
    let simulation = peek::<usize>(state + STATE_SIMULATION)?;
    (peek::<usize>(simulation)? == base + SIMULATION_VTABLE).then_some((state, simulation))
}

/// How far trees are drawn in detail, and at all.
pub(in crate::tweaks) fn tree_distances() -> Option<usize> {
    running().map(|(state, _)| state + TREE_DISTANCES)
}

/// The scene of the running world.
pub(in crate::tweaks) fn scene() -> Option<usize> {
    running().map(|(state, _)| state + STATE_VEHICLES - SCENE_VEHICLES)
}

/// The distances at which the game loads and unloads what is in the world, and whose world it is.
pub(in crate::tweaks) fn loading() -> Option<usize> {
    running().map(|(state, _)| state + STATE_VEHICLES - SCENE_VEHICLES + SCENE_LOADING)
}

/// Whether this is somebody else's server. `None` while that can't be told.
pub(in crate::tweaks) fn guest() -> Option<bool> {
    // The game keeps this mark on vehicles from a workbench only where the world is run.
    let host = || {
        let (state, _) = running()?;
        let entities = pointers(state + STATE_VEHICLES - SCENE_VEHICLES + SCENE_ENTITIES)?;
        entities.iter().any(|&entity| {
            peek::<u32>(entity + ENTITY_KIND) == Some(2) && peek::<u8>(entity + ENTITY_PLAYER_MADE) == Some(1)
        }).then_some(false)
    };
    joined().or_else(host)
}

fn data() -> Option<usize> {
    let vtable = unsafe { GetModuleHandleA(std::ptr::null()) } as usize + APPLICATION_DATA_VTABLE;
    let application = application()?;
    let words = peek::<[usize; APP_STATE / 8]>(application)?;
    let data = match words.iter().position(|&word| word == vtable) {
        Some(index) => application + index * 8,
        None => words.into_iter().find(|&word| {
            word > 0x1_0000 && word < 0x7FFF_FFFF_0000 && word % 8 == 0 && peek::<usize>(word) == Some(vtable)
        })?,
    };
    Some(data)
}

/// My number on Steam, which is on the vehicles I made.
fn steam() -> Option<u64> {
    let me = peek::<usize>(data()? + DATA_ME).filter(|&me| me != 0)?;
    peek::<u64>(me + PLAYER_STEAM).filter(|&id| id != 0)
}

fn made_by(entity: usize, steam: u64) -> bool {
    peek::<Ring>(entity + ENTITY_AUTHORS)
        .filter(|ring| ring.valid() && ring.count < 64)
        .is_some_and(|ring| ring.entries(AUTHOR).any(|author| peek::<u64>(author) == Some(steam)))
}

fn joined() -> Option<bool> {
    let data = data()?;
    match peek::<usize>(data + DATA_ME).filter(|&me| me != 0) {
        Some(me) => Some(peek::<u16>(me + PLAYER_PEER)? > 0),
        None => Some(pointers(data + DATA_PLAYERS)?.len() > 1),
    }
}

/// A server doesn't send who owns a vehicle, only the name of who made it, for the map.
fn marked_as_mine(vehicles: usize) -> HashSet<i32> {
    let name = || {
        let me = peek::<usize>(data()? + DATA_ME).filter(|&me| me != 0)?;
        text(me + PLAYER_NAME).filter(|name| !name.is_empty())
    };
    let Some(name) = name() else { return HashSet::new() };
    pointers(vehicles - SCENE_VEHICLES + SCENE_MARKS)
        .unwrap_or_default()
        .into_iter()
        .filter(|&mark| text(mark + MARK_AUTHOR).as_ref() == Some(&name))
        .filter_map(|mark| peek(mark + MARK_ID))
        .collect()
}

fn pointers(ring: usize) -> Option<Vec<usize>> {
    let ring = peek::<Ring>(ring)?;
    if !ring.valid() || ring.count > 100_000 {
        return None;
    }
    ring.entries(size_of::<usize>()).map(peek::<usize>).collect()
}

/// The vehicle of an entry in the world's list, and where it is.
fn vehicle_of(entry: usize) -> Option<(usize, Mat4)> {
    let removed = peek::<u8>(entry)?;
    let vehicle = peek::<usize>(entry + 8)?;
    if removed != 0 || vehicle == 0 || peek::<u32>(entry + 0x10)? != ENTRY_VEHICLE {
        return None;
    }
    Some((vehicle, peek::<Mat4>(vehicle + game::VEHICLE_TRANSFORM)?))
}

fn text(at: usize) -> Option<String> {
    let (text, length) = peek::<(usize, u32)>(at).filter(|&(text, length)| text != 0 && (1..200).contains(&length))?;
    let bytes: Option<Vec<u8>> = (0..length as usize).map(|i| peek::<u8>(text + i)).collect();
    String::from_utf8(bytes?).ok()
}

fn name_of(entry: usize, vehicle: usize) -> String {
    let id = peek::<i32>(entry + ENTRY_ID).unwrap_or(-1);
    match text(vehicle + VEHICLE_NAME) {
        Some(name) => format!("{name} ({id})"),
        None => format!("vehicle {id}"),
    }
}

fn distance(a: &Mat4, b: &Mat4) -> f64 {
    (0..3).map(|i| (a[12 + i] - b[12 + i]).powi(2)).sum::<f64>().sqrt()
}

/// Voxels of a body to metres in the world.
pub fn place(matrix: &Mat4, voxel: [f64; 3]) -> [f64; 3] {
    let p = voxel.map(|v| v * VOXEL);
    std::array::from_fn(|i| matrix[i] * p[0] + matrix[4 + i] * p[1] + matrix[8 + i] * p[2] + matrix[12 + i])
}

/// One target on a radar's composite.
#[derive(Clone)]
pub struct Contact {
    /// Name of the radar, empty when it has none.
    pub radar: String,
    /// Counted from 1, like the channels: on/off channel `slot`, numbers from `slot * 4 - 3`.
    pub slot: usize,
    /// As the composite has them, noise included: metres, turns, turns, ticks since the scan that found it.
    pub numbers: [f32; 4],
    /// Physics body, 0 for things without one.
    body: usize,
    pub at: [f64; 3],
    source: usize,
    /// When it was last on the composite: a turning radar loses its targets between two passes.
    pub seen: Instant,
}

/// A target that is off the composite is still shown for this long.
const HOLD: Duration = Duration::from_secs(3);

/// What the radar's last scan came back with. The game writes these entries to the composite in this order.
fn contacts(radar: &Radar) -> Vec<Contact> {
    let Some(ring) = peek::<Ring>(radar.address + RADAR_FOUND) else { return Vec::new() };
    if !ring.valid() || ring.count as usize > RADAR_SLOTS {
        return Vec::new();
    }
    let Some(taken) = peek::<u32>(radar.address + RADAR_COMPOSITE) else { return Vec::new() };
    ring.entries(RADAR_ENTRY)
        .enumerate()
        .filter(|(slot, _)| taken >> slot & 1 == 1)
        .filter_map(|(slot, entry)| {
            Some(Contact {
                radar: radar.name.clone(),
                slot: slot + 1,
                numbers: peek(radar.address + RADAR_COMPOSITE + 4 + slot * 16)?,
                body: peek(entry)?,
                at: peek(entry + 8)?,
                source: radar.address,
                seen: Instant::now(),
            })
        })
        .collect()
}

impl View {
    pub fn eye(&self) -> Mat4 {
        self.camera()
    }

    /// How far a point is from a radar and whether the beam is on it now. `None` when the beam
    /// never gets there, however the radar sweeps.
    pub fn sees(&self, radar: &Radar, point: [f64; 3]) -> Option<(f64, bool)> {
        let matrix = game::multiply(&self.vehicle, self.bodies.get(radar.body)?);
        let origin = place(&matrix, radar.position);
        let d: [f64; 3] = std::array::from_fn(|i| point[i] - origin[i]);
        let local: [f64; 3] = std::array::from_fn(|axis| (0..3).map(|i| d[i] * matrix[axis * 4 + i]).sum());
        let away = dot(local, local).sqrt();
        let inside = |yaw: f64| radar.holds(yaw, local);
        if inside(radar.beam.yaw) {
            return Some((away, true));
        }
        let limit = match radar.beam.sweep {
            Sweep::Full => 180.,
            Sweep::Limited(limit) => limit,
            Sweep::Fixed | Sweep::Aimed => return None,
        };
        let towards = dot(local, radar.right).atan2(dot(local, radar.forward)).to_degrees();
        inside(towards.clamp(-limit, limit)).then_some((away, false))
    }
}

struct Known {
    blocks: Vec<u32>,
    /// Address, definition and body of each radar.
    radars: Vec<(usize, usize, usize)>,
    /// The same for guns and rocket launchers.
    weapons: Vec<(usize, usize, usize)>,
    scanned: Instant,
}

/// A vehicle near the camera.
#[derive(Clone)]
pub struct Nearby {
    pub vehicle: usize,
    /// Unloaded by the game: drawn as it was.
    pub asleep: bool,
    pub view: View,
    pub radars: Vec<Radar>,
    pub weapons: Vec<Weapon>,
}

/// What a radar should pick up.
#[derive(Clone)]
pub struct Target {
    pub vehicle: usize,
    pub name: String,
    /// In the beam right now, not just within its sweep.
    pub in_beam: bool,
    /// The radar's last scan found it.
    pub found: bool,
    pub distance: f64,
    pub strength: f64,
    /// Where it is on the composites of the radars that found it.
    pub contacts: Vec<Contact>,
}

/// What the overlay keeps of a vehicle, for when the game unloads it.
struct Memory {
    near: Nearby,
    /// Where the world's own record had it then.
    at: [f64; 3],
}

/// What the block of a definition is to this overlay.
#[derive(Clone, Copy, PartialEq)]
enum Use {
    Radar,
    Weapon,
    Nothing,
}

#[derive(Default)]
pub struct World {
    known: HashMap<usize, Known>,
    uses: HashMap<usize, Use>,
    tables: Option<Option<Tables>>,
    memory: HashMap<i32, Memory>,
    targets: Vec<Target>,
    held: Vec<Contact>,
    /// Detections that belong to no vehicle.
    pub loose: Vec<Contact>,
    looked: Option<Instant>,
    vehicles: usize,
    /// Asked once a second.
    marked: Option<(Instant, HashSet<i32>)>,
    guest: Option<(Instant, bool)>,
}

impl World {
    /// Radars and weapons of the vehicles around the camera, with the view to draw them.
    pub fn nearby(&mut self, distance: f64, weapons: bool) -> Vec<Nearby> {
        self.vehicles = 0;
        self.find(distance, weapons).unwrap_or_default()
    }

    /// Every vehicle these radars should pick up, with the game's own rule: the middle of one of
    /// its bodies is in the beam and in range, and it is heavy enough for its distance.
    pub fn targets(&mut self, nearby: &[Nearby]) -> &[Target] {
        for radar in nearby.iter().filter(|near| !near.asleep).flat_map(|near| &near.radars) {
            for contact in contacts(radar) {
                self.held.retain(|old| old.source != contact.source || old.body != contact.body);
                self.held.push(contact);
            }
        }
        self.held.retain(|contact| contact.seen.elapsed() < HOLD);
        if self.looked.is_some_and(|last| last.elapsed() < LOOK) {
            return &self.targets;
        }
        self.looked = Some(Instant::now());
        self.targets = self.look(nearby).unwrap_or_default();
        &self.targets
    }

    fn look(&mut self, nearby: &[Nearby]) -> Option<Vec<Target>> {
        let radars: Vec<_> = nearby
            .iter()
            .filter(|near| !near.asleep)
            .flat_map(|near| near.radars.iter().map(move |radar| (near, radar)))
            .filter(|(_, radar)| radar.beam.range > 0.)
            .collect();
        if radars.is_empty() || self.vehicles == 0 {
            self.loose.clear();
            return None;
        }
        let eye = nearby.first()?.view.eye();
        let guest = self.guest();
        let found: Vec<Vec<Contact>> = radars
            .iter()
            .map(|(_, radar)| self.held.iter().filter(|contact| contact.source == radar.address).cloned().collect())
            .collect();
        let mut loose: Vec<Contact> = found.iter().flatten().cloned().collect();
        if guest {
            loose.retain(|contact| (0..3).map(|i| (contact.at[i] - eye[12 + i]).powi(2)).sum::<f64>() < NEARBY * NEARBY);
        }
        let mut targets = Vec::new();
        for entry in pointers(self.vehicles)? {
            let Some((vehicle, transform)) = vehicle_of(entry) else { continue };
            if guest && distance(&transform, &eye) > NEARBY {
                continue;
            }
            let bodies: Vec<_> = pointers(vehicle)
                .unwrap_or_default()
                .into_iter()
                .filter_map(|body| {
                    let physics = peek::<usize>(body + BODY_PHYSICS).filter(|&at| at != 0)?;
                    let mass = f64::from(peek::<f32>(physics + PHYSICS_MASS)?);
                    (mass > 0.).then_some((physics, mass, peek::<[f64; 3]>(physics + PHYSICS_CENTER)?))
                })
                .collect();
            loose.retain(|contact| bodies.iter().all(|&(physics, ..)| physics != contact.body));
            for ((near, radar), found) in radars.iter().zip(&found) {
                if near.vehicle == vehicle {
                    continue;
                }
                let reach = peek::<f32>(radar.address + RADAR_REACH)
                    .map(f64::from)
                    .filter(|reach| reach.is_finite() && *reach > 0. && radar.beam.interval.is_some())
                    .unwrap_or(radar.beam.range);
                let best = bodies
                    .iter()
                    .filter_map(|&(_, mass, center)| {
                        let (away, in_beam) = near.view.sees(radar, center)?;
                        let strength = reach / 10_000. * mass / away.max(0.01);
                        (away <= reach && strength > WEAKEST).then_some((in_beam, strength, away))
                    })
                    .max_by(|a, b| a.0.cmp(&b.0).then(a.1.total_cmp(&b.1)));
                let contacts: Vec<Contact> =
                    found.iter().filter(|c| bodies.iter().any(|&(physics, ..)| physics == c.body)).cloned().collect();
                // Found by the scan is found, whatever the rule above makes of where it is by now.
                let best = best.or_else(|| contacts.first().map(|c| (false, 0., f64::from(c.numbers[0]))));
                if let Some((in_beam, strength, distance)) = best {
                    targets.push(Target {
                        vehicle,
                        name: name_of(entry, vehicle),
                        in_beam,
                        found: contacts.iter().any(|contact| contact.seen.elapsed() < LOOK * 2),
                        distance,
                        strength,
                        contacts,
                    });
                }
            }
        }
        self.loose = loose;
        Some(targets)
    }

    /// The box around a vehicle: a matrix from its main body to the world, and two corners in voxels.
    pub fn bounds(vehicle: usize) -> Option<(Mat4, [f64; 3], [f64; 3])> {
        let transform = peek::<Mat4>(vehicle + game::VEHICLE_TRANSFORM)?;
        let mut main: Option<(f64, Mat4)> = None;
        let mut boxes = Vec::new();
        for body in pointers(vehicle)? {
            let render = peek::<[f32; 16]>(body + game::BODY_RENDER_TRANSFORM)?.map(f64::from);
            let matrix = game::multiply(&transform, &render);
            let bounds = peek::<[f64; 6]>(body + BODY_BOUNDS)?.map(|v| v / VOXEL);
            if bounds.iter().any(|v| !(v.abs() < 4000.)) || (0..3).any(|i| bounds[i] > bounds[3 + i]) {
                continue;
            }
            let size: f64 = (0..3).map(|i| bounds[3 + i] - bounds[i]).product();
            if main.as_ref().map_or(true, |(most, _)| size > *most) {
                main = Some((size, matrix));
            }
            boxes.push((matrix, bounds));
        }
        let (_, main) = main?;
        let (mut low, mut high) = ([f64::MAX; 3], [f64::MIN; 3]);
        for (matrix, b) in boxes {
            for corner in 0..8 {
                let local: [f64; 3] = std::array::from_fn(|i| if corner >> i & 1 == 1 { b[3 + i] } else { b[i] });
                let world = place(&matrix, local);
                let relative: [f64; 3] = std::array::from_fn(|i| world[i] - main[12 + i]);
                for axis in 0..3 {
                    let along = (0..3).map(|i| relative[i] * main[axis * 4 + i]).sum::<f64>() / VOXEL;
                    low[axis] = low[axis].min(along);
                    high[axis] = high[axis].max(along);
                }
            }
        }
        Some((main, low, high))
    }

    /// Unknown counts as somebody else's server. Once known it stays known for this world: one failed look used to
    /// cut the drawings off at 100 m.
    pub fn guest(&mut self) -> bool {
        match self.guest {
            Some((when, guest)) if when.elapsed() < Duration::from_secs(1) => guest,
            #[cfg(not(feature = "selftest"))]
            Some((_, false)) => {
                let guest = guest().unwrap_or(false);
                self.guest = Some((Instant::now(), guest));
                guest
            },
            _ => {
                #[cfg(not(feature = "selftest"))]
                let guest = guest().unwrap_or(true);
                #[cfg(feature = "selftest")]
                let guest = guest().unwrap_or(false);
                self.guest = Some((Instant::now(), guest));
                guest
            },
        }
    }

    #[cfg(feature = "selftest")]
    fn find(&mut self, distance: f64, weapons: bool) -> Option<Vec<Nearby>> {
        let (vehicles, eye, fov) = super::selftest::world_view()?;
        self.around(vehicles, eye, fov, distance, weapons)
    }

    #[cfg(not(feature = "selftest"))]
    fn find(&mut self, distance: f64, weapons: bool) -> Option<Vec<Nearby>> {
        let base = unsafe { GetModuleHandleA(std::ptr::null()) } as usize;
        let Some((state, simulation)) = running() else {
            // Back in the menu: the next world may be somebody else's.
            self.guest = None;
            self.memory.clear();
            return None;
        };
        let camera = simulation + SIMULATION_CAMERA;
        if peek::<usize>(camera)? != base + CAMERA_VTABLE {
            return None;
        }
        let eye = peek::<Mat4>(camera + game::CAMERA_WORLD)?;
        let fov = peek::<f32>(camera + game::CAMERA_FOV)?;
        self.around(state + STATE_VEHICLES, eye, fov, distance, weapons)
    }

    pub(super) fn around(
        &mut self,
        vehicles: usize,
        eye: Mat4,
        fov: f32,
        reach: f64,
        weapons: bool,
    ) -> Option<Vec<Nearby>> {
        self.vehicles = vehicles;
        let guest = self.guest();
        let me = if guest { steam() } else { None };
        if !guest {
            self.marked = None;
        } else if !self.marked.as_ref().is_some_and(|(when, _)| when.elapsed() < Duration::from_secs(1)) {
            self.marked = Some((Instant::now(), marked_as_mine(vehicles)));
        }
        let marked = self.marked.as_ref().map(|(_, ids)| ids.clone()).unwrap_or_default();
        // On somebody else's server only my own vehicles are drawn from afar.
        let limit = |mine: bool| if guest && !mine { reach.min(NEARBY) } else { reach };
        let entities: HashMap<i32, usize> = pointers(vehicles - SCENE_VEHICLES + SCENE_ENTITIES)
            .unwrap_or_default()
            .into_iter()
            .filter_map(|entity| {
                let head = peek::<[i32; 4]>(entity)?;
                (head[ENTITY_KIND / 4] == 2).then_some((head[ENTITY_ID / 4], entity))
            })
            .collect();
        let mut result = Vec::new();
        let mut present = Vec::new();
        let mut scans = 1; // spreads the slow part over several frames
        for entry in pointers(vehicles)? {
            let Some((vehicle, transform)) = vehicle_of(entry) else { continue };
            let id = peek::<i32>(entry + ENTRY_ID).unwrap_or(-1);
            let entity = entities.get(&id).copied();
            let mine = marked.contains(&id) || me.is_some_and(|me| entity.is_some_and(|entity| made_by(entity, me)));
            if !(distance(&transform, &eye) < limit(mine)) {
                continue;
            }
            present.push(vehicle);
            if let Some(found) = self.vehicle(vehicle, transform, eye, fov, &mut scans, weapons) {
                if let Some(place) = entity.and_then(|entity| peek::<Mat4>(entity + ENTITY_TRANSFORM)) {
                    self.memory.insert(id, Memory { near: found.clone(), at: [place[12], place[13], place[14]] });
                }
                result.push(found);
            }
        }
        self.known.retain(|vehicle, _| present.contains(vehicle));
        // Vehicles the game has unloaded stand still, so their radars are where they were.
        for (&id, &entity) in &entities {
            let Some(memory) = self.memory.get(&id) else { continue };
            let loaded = peek::<usize>(entity + ENTITY_LOADED).filter(|&entry| entry != 0).and_then(vehicle_of);
            let Some(place) = peek::<Mat4>(entity + ENTITY_TRANSFORM) else { continue };
            if loaded.is_some() || present.contains(&memory.near.vehicle) {
                continue;
            }
            let mut transform = memory.near.view.vehicle;
            for i in 0..3 {
                transform[12 + i] += place[12 + i] - memory.at[i];
            }
            let mine = me.is_some_and(|me| made_by(entity, me));
            if !(distance(&transform, &eye) < limit(mine)) {
                continue;
            }
            let Some(view) = View::new(eye, fov, transform, memory.near.view.bodies.clone()) else { continue };
            result.push(Nearby { asleep: true, view, weapons: Vec::new(), ..memory.near.clone() });
        }
        self.memory.retain(|id, _| entities.contains_key(id));
        Some(result)
    }

    fn vehicle(
        &mut self,
        vehicle: usize,
        transform: Mat4,
        eye: Mat4,
        fov: f32,
        scans: &mut u32,
        weapons: bool,
    ) -> Option<Nearby> {
        let bodies = pointers(vehicle)?;
        let blocks: Vec<u32> = bodies
            .iter()
            .map(|body| peek::<Ring>(body + BODY_COMPONENTS).map_or(0, |ring| ring.count))
            .collect();
        let fresh = self
            .known
            .get(&vehicle)
            .is_some_and(|known| known.blocks == blocks && known.scanned.elapsed() < RESCAN);
        if !fresh && *scans > 0 {
            *scans -= 1;
            let (mut radars, mut weapons) = (Vec::new(), Vec::new());
            for (index, body) in bodies.iter().enumerate() {
                for component in pointers(body + BODY_COMPONENTS).unwrap_or_default() {
                    let Some(definition) = peek::<usize>(component + COMPONENT_DEFINITION) else {
                        continue;
                    };
                    let kind = *self.uses.entry(definition).or_insert_with(|| {
                        if game::beam(&peek::<[u8; 4]>, component, definition, true).is_some() {
                            Use::Radar
                        } else if weapons::fires(definition) {
                            Use::Weapon
                        } else {
                            Use::Nothing
                        }
                    });
                    match kind {
                        Use::Radar => radars.push((component, definition, index)),
                        Use::Weapon => weapons.push((component, definition, index)),
                        Use::Nothing => {},
                    }
                }
            }
            self.known.insert(vehicle, Known { blocks, radars, weapons, scanned: Instant::now() });
        }

        let known = self.known.get(&vehicle)?;
        if known.radars.is_empty() && (known.weapons.is_empty() || !weapons) {
            return None;
        }
        let matrices = bodies
            .iter()
            .map(|body| {
                peek::<[f32; 16]>(body + game::BODY_RENDER_TRANSFORM).map(|m| m.map(f64::from))
            })
            .collect::<Option<Vec<_>>>()?;
        let view = View::new(eye, fov, transform, matrices)?;
        let base = unsafe { GetModuleHandleA(std::ptr::null()) } as usize;
        let endless = peek::<u8>(base + SETTINGS + ENDLESS_BATTERIES) == Some(1);
        let radars = known
            .radars
            .iter()
            .filter_map(|&(component, definition, body)| {
                if peek::<usize>(component + COMPONENT_DEFINITION)? != definition {
                    return None;
                }
                let beam = game::beam(&peek::<[u8; 4]>, component, definition, true)?;
                let position = peek::<[i32; 3]>(component + COMPONENT_POSITION)?;
                let matrix = peek(component + COMPONENT_MATRIX)?;
                let seeker = peek::<i32>(definition + game::DEFINITION_RADAR_TYPE)? == 1;
                let flags = peek(definition + game::DEFINITION_MIRROR)?;
                let [right, up, forward] = game::radar_axes(matrix, flags, seeker);
                Some(Radar {
                    address: component,
                    name: text(component + COMPONENT_NAME).unwrap_or_default(),
                    body,
                    position: position.map(f64::from),
                    right,
                    up,
                    forward,
                    beam,
                    on: game::radar_on(&peek::<[u8; 4]>, component, definition, endless).unwrap_or(true),
                })
            })
            .collect();
        let tables = if weapons { *self.tables.get_or_insert_with(Tables::find) } else { None };
        let weapons = tables.map_or_else(Vec::new, |tables| {
            known
                .weapons
                .iter()
                .filter_map(|&(component, definition, body)| {
                    if peek::<usize>(component + COMPONENT_DEFINITION)? != definition {
                        return None;
                    }
                    let matrix = game::multiply(&view.vehicle, view.bodies.get(body)?);
                    let physics = peek::<usize>(bodies.get(body)? + BODY_PHYSICS)?;
                    let moving = peek::<[f32; 3]>(physics + PHYSICS_SPEED).unwrap_or_default().map(f64::from);
                    weapons::read(tables, component, definition, &|at| place(&matrix, at), moving)
                })
                .collect()
        });
        Some(Nearby { vehicle, asleep: false, view, radars, weapons })
    }
}
