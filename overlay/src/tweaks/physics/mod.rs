//! Less work for the game's physics engine, Bullet. Contacts between bodies are in `contacts`, the rest is about NPCs.
//!
//! An NPC is three bodies, three sensors and about ten hitboxes on its limbs. Two things in there cost
//! time and change nothing:
//!
//! * The hitboxes sit in the same collision group, so Bullet tests all that overlap against each other,
//!   those of one NPC too. Nothing reads the result. Shots are ray tests and don't use these pairs.
//! * The game wakes the bodies in every tick, so somebody who stands still is solved like somebody who falls.
//!
//! No code of the game is changed. Bullet has places for functions of the program that uses it. The game leaves two of
//! them empty, a filter for pairs and a call before each step. Those are filled here, and the one for each pair is put before Bullet's own.

use std::{
    collections::HashMap,
    sync::{
        atomic::{AtomicBool, AtomicU32, AtomicUsize, Ordering::Relaxed},
        Mutex,
    },
    time::{Duration, Instant},
};

use hudhook::imgui::Ui;
use winapi::um::libloaderapi::GetModuleHandleA;

use super::{editor_tools::world::peek, Defaults, Tweak, TweakBuilder, TweakConfig};

mod contacts;

#[cfg(not(feature = "selftest"))]
mod exe {
    pub const WORLD_VTABLE: usize = 0xBA_A4C0;
    pub const PAIRS_VTABLE: usize = 0xBA_7570;
}
#[cfg(feature = "selftest")]
mod exe {
    // of the server, which the self test runs in
    pub const WORLD_VTABLE: usize = 0x93_E358;
    pub const PAIRS_VTABLE: usize = 0x93_D8F0;
}

/// Bullet 2.8 with doubles, as the game is built with it.
const WORLD_DISPATCHER: usize = 0x28;
const WORLD_BROADPHASE: usize = 0x78;
const WORLD_BEFORE_STEP: usize = 0x98;
const WORLD_SCENE: usize = 0xA0;
const WORLD_OBJECTS: usize = 0x08;
const WORLD_BODIES: usize = 0x1C0;
const ARRAY_COUNT: usize = 0x04;
const ARRAY_DATA: usize = 0x10;
const BROADPHASE_PAIRS: usize = 0xA0;
const PAIRS_ARRAY: usize = 0x08;
const PAIRS_FILTER: usize = 0x28;
const PAIR_SIZE: usize = 0x20;
const PAIRS_REMOVE: usize = 2;

const BODY_POSITION: usize = 0x70;
const BODY_PROXY: usize = 0x180;
const BODY_FLAGS: usize = 0x1A0;
const BODY_KIND: usize = 0x1F0;
const BODY_ISLAND: usize = 0x1A4;
const BODY_STATE: usize = 0x1B0;
const BODY_USER: usize = 0x1F8;
const BODY_IGNORES: usize = 0x228;
const BODY_SPEED: usize = 0x390;
const BODY_SPIN: usize = 0x3B0;
const BODY_FACTOR: usize = 0x3E0;
const BODY_GRAVITY: usize = 0x400;
const BODY_FORCE: usize = 0x460;
const BODY_TORQUE: usize = 0x480;
/// The character a body belongs to, in the object the game keeps for it.
const USER_OWNER: usize = 0xC0;

const AWAKE: i32 = 1;
const ASLEEP: i32 = 2;
const NEVER_SLEEPS: i32 = 4;

/// Collision groups the game gives the parts of a character.
const GROUP_BODY: i32 = 0x120;
const GROUP_SENSOR: i32 = 0x220;
/// Animals have one of its bits in theirs, so both count.
const GROUP_HITBOX: i32 = 0x820;

/// Steps without any movement until somebody rests. The game takes 3 in a tick, or fewer if set so.
const STILL: u32 = 30;
/// Every this many steps somebody who rests is worked out in full, to notice a floor that is gone.
const CHECK: u32 = 16;

static PAIRS: AtomicBool = AtomicBool::new(false);
static REST: AtomicBool = AtomicBool::new(false);
/// The filter was put in just now: the pairs it would have refused have to go.
static CLEAN: AtomicBool = AtomicBool::new(false);
/// The world our functions are in, 0 if none.
static WORLD: AtomicUsize = AtomicUsize::new(0);
static PEOPLE: AtomicU32 = AtomicU32::new(0);
static RESTING: AtomicU32 = AtomicU32::new(0);
static MICROS: AtomicU32 = AtomicU32::new(0);
static CROWD: Mutex<Option<Crowd>> = Mutex::new(None);

#[repr(C)]
struct Proxy {
    object: usize,
    group: i32,
    mask: i32,
}

type BeforeStep = extern "system" fn(usize, f64);

#[repr(C)]
struct FilterTable {
    drop: extern "system" fn(usize, u32) -> usize,
    wants: extern "system" fn(usize, *const Proxy, *const Proxy) -> bool,
}
#[repr(C)]
struct Filter(&'static FilterTable);
static FILTER_TABLE: FilterTable = FilterTable { drop: keep, wants };
static FILTER: Filter = Filter(&FILTER_TABLE);

extern "system" fn keep(this: usize, _: u32) -> usize {
    this
}

fn both_hitboxes(a: &Proxy, b: &Proxy) -> bool {
    a.group & b.group & GROUP_HITBOX == GROUP_HITBOX
}

/// Bullet's own rule, without hitbox against hitbox.
extern "system" fn wants(_: usize, a: *const Proxy, b: *const Proxy) -> bool {
    let (a, b) = unsafe { (&*a, &*b) };
    a.group & b.mask != 0 && b.group & a.mask != 0 && !(both_hitboxes(a, b) && PAIRS.load(Relaxed))
}

unsafe fn get<T: Copy>(at: usize) -> T {
    (at as *const T).read()
}
unsafe fn set<T: Copy>(at: usize, value: T) {
    (at as *mut T).write(value);
}
unsafe fn array<'a>(at: usize) -> &'a [usize] {
    let (count, data) = (get::<i32>(at + ARRAY_COUNT), get::<usize>(at + ARRAY_DATA));
    if count <= 0 || data == 0 { &[] } else { std::slice::from_raw_parts(data as *const usize, count as usize) }
}
unsafe fn group(body: usize) -> i32 {
    let proxy = get::<usize>(body + BODY_PROXY);
    if proxy == 0 { 0 } else { (*(proxy as *const Proxy)).group }
}
unsafe fn owner(body: usize) -> Option<usize> {
    let user = get::<usize>(body + BODY_USER);
    (user != 0).then(|| get::<usize>(user + USER_OWNER)).filter(|&owner| owner != 0)
}

#[derive(Clone, Copy, Default)]
struct Part {
    body: usize,
    /// What the game had set.
    state: i32,
}

#[derive(Default)]
struct Person {
    seen: u32,
    still: u32,
    resting: bool,
    quiet: bool,
    island: i32,
    place: [f64; 3],
    parts: [Part; 4],
    count: usize,
}

#[derive(Default)]
struct Crowd {
    world: usize,
    step: u32,
    people: HashMap<usize, Person>,
    /// Islands with something in them that is awake.
    busy: Vec<bool>,
}

/// Whether a body has its gravity in this step already. Bullet adds it once for several steps, and not to who sleeps. Kept in the
/// fourth number of the torque, which nothing uses and Bullet clears together with the forces.
unsafe fn has_gravity(body: usize) -> bool {
    let mark = body + BODY_TORQUE + 0x18;
    if get::<f64>(mark) == 0. {
        set(mark, if get::<i32>(body + BODY_STATE) == ASLEEP { 2. } else { 1. });
    }
    get::<f64>(mark) == 1.
}

unsafe fn add_gravity(body: usize) {
    for axis in (0..0x18).step_by(8) {
        let force = body + BODY_FORCE + axis;
        set(force, get::<f64>(force) + get::<f64>(body + BODY_GRAVITY + axis) * get::<f64>(body + BODY_FACTOR + axis));
    }
    set(body + BODY_TORQUE + 0x18, 1f64);
}

/// Neither moving, nor turning, nor pushed by anything but gravity.
unsafe fn is_still(body: usize) -> bool {
    let length = |at: usize| get::<[f64; 3]>(body + at).iter().map(|v| v * v).sum::<f64>();
    let held = if has_gravity(body) { 1. } else { 0. };
    let [force, gravity, factor, torque] =
        [BODY_FORCE, BODY_GRAVITY, BODY_FACTOR, BODY_TORQUE].map(|at| get::<[f64; 3]>(body + at));
    let push: f64 = (0..3).map(|i| (force[i] - held * gravity[i] * factor[i]).abs() + torque[i].abs()).sum();
    // Written so that a NaN counts as moving.
    length(BODY_SPEED) <= 4e-4 && length(BODY_SPIN) <= 4e-3 && push <= 1e-3
}

impl Person {
    unsafe fn wake(&mut self) {
        for part in &self.parts[..self.count] {
            if !has_gravity(part.body) {
                add_gravity(part.body);
            }
            set(part.body + BODY_STATE, part.state);
        }
    }
}

impl Crowd {
    fn busy(&mut self, island: i32) {
        if let Some(busy) = usize::try_from(island).ok().and_then(|island| self.busy.get_mut(island)) {
            *busy = true;
        }
    }
    fn is_busy(&self, island: i32) -> bool {
        usize::try_from(island).ok().and_then(|island| self.busy.get(island)).copied().unwrap_or(true)
    }

    unsafe fn step(&mut self, world: usize, rest: bool) {
        if self.world != world {
            *self = Self { world, ..Self::default() };
        }
        self.step = self.step.wrapping_add(1);
        let step = self.step;
        self.busy.clear();
        self.busy.resize(array(world + WORLD_OBJECTS).len() + 1, false);

        for &body in array(world + WORLD_BODIES) {
            let (island, state) = (get::<i32>(body + BODY_ISLAND), get::<i32>(body + BODY_STATE));
            let Some(owner) = (group(body) == GROUP_BODY).then(|| owner(body)).flatten() else {
                if state != ASLEEP {
                    self.busy(island);
                }
                continue;
            };
            let person = self.people.entry(owner).or_default();
            if person.seen != step {
                if person.seen != step.wrapping_sub(1) {
                    *person = Person::default();
                }
                (person.seen, person.count, person.quiet, person.island) = (step, 0, true, island);
            }
            if person.count == person.parts.len() {
                person.quiet = false;
                continue;
            }
            let part = &mut person.parts[person.count];
            if part.body != body {
                // The game's own setting, even if this is somebody who rested before.
                *part = Part { body, state: if state == ASLEEP { AWAKE } else { state } };
                person.quiet = false;
            } else if !person.resting {
                part.state = if state == NEVER_SLEEPS || part.state != NEVER_SLEEPS { state } else { part.state };
                if part.state == ASLEEP {
                    part.state = AWAKE;
                }
            }
            person.count += 1;
            person.quiet &= island == person.island && is_still(body);
            if person.count == 1 {
                let place = get::<[f64; 3]>(body + BODY_POSITION);
                person.quiet &= (0..3).map(|i| (place[i] - person.place[i]).abs()).sum::<f64>() <= 2e-3;
                person.place = place;
            }
        }
        self.people.retain(|_, person| person.seen == step);

        let mut awake = Vec::new();
        for person in self.people.values_mut() {
            person.still = if rest && person.quiet && person.count > 1 { person.still.saturating_add(1) } else { 0 };
            if person.still < STILL {
                awake.push(person.island);
            }
        }
        for island in awake {
            self.busy(island);
        }

        let mut resting = 0;
        let mut people = std::mem::take(&mut self.people);
        for person in people.values_mut() {
            let may = person.still >= STILL && !self.is_busy(person.island);
            if may && step.wrapping_add(person.island as u32) % CHECK != 0 {
                for part in &person.parts[..person.count] {
                    set(part.body + BODY_STATE, ASLEEP);
                }
                person.resting = true;
            } else if person.resting {
                person.wake();
                person.resting = may;
            }
            resting += u32::from(person.resting);
        }
        // The sensors around somebody keep what they touch, as long as nothing awake comes near.
        for &object in array(world + WORLD_OBJECTS) {
            if group(object) & GROUP_SENSOR != GROUP_SENSOR {
                continue;
            }
            let Some(&body) = array(object + BODY_IGNORES).first() else { continue };
            if group(body) != GROUP_BODY {
                continue;
            }
            if let Some(person) = owner(body).and_then(|owner| people.get(&owner)) {
                let asleep = person.count > 0 && get::<i32>(person.parts[0].body + BODY_STATE) == ASLEEP;
                set(object + BODY_STATE, if asleep { ASLEEP } else { AWAKE });
            }
        }
        PEOPLE.store(people.len() as u32, Relaxed);
        RESTING.store(resting, Relaxed);
        self.people = people;
    }
}

/// The pairs of two hitboxes that are there already.
unsafe fn clean(world: usize) {
    let pairs = get::<usize>(get::<usize>(world + WORLD_BROADPHASE) + BROADPHASE_PAIRS);
    let remove: extern "system" fn(usize, usize, usize, usize) -> usize =
        std::mem::transmute(get::<usize>(get::<usize>(pairs) + PAIRS_REMOVE * 8));
    let mut index = get::<i32>(pairs + PAIRS_ARRAY + ARRAY_COUNT);
    while index > 0 {
        index -= 1;
        // The last pair moves to where one was taken out, and that one was looked at before.
        if index >= get::<i32>(pairs + PAIRS_ARRAY + ARRAY_COUNT) {
            continue;
        }
        let pair = get::<usize>(pairs + PAIRS_ARRAY + ARRAY_DATA) + index as usize * PAIR_SIZE;
        let (a, b) = (get::<usize>(pair), get::<usize>(pair + 8));
        if both_hitboxes(&*(a as *const Proxy), &*(b as *const Proxy)) {
            remove(pairs, a, b, get::<usize>(world + WORLD_DISPATCHER));
        }
    }
}

/// Called by Bullet on the game's physics thread before each step.
extern "system" fn before_step(world: usize, _: f64) {
    let began = Instant::now();
    if WORLD.load(Relaxed) != world {
        return;
    }
    let Ok(mut crowd) = CROWD.lock() else { return };
    unsafe {
        if PAIRS.load(Relaxed) && CLEAN.swap(false, Relaxed) {
            clean(world);
        }
        let first = array(world + WORLD_BODIES).first().is_some_and(|&body| {
            let first = get::<f64>(body + BODY_TORQUE + 0x18) == 0.;
            has_gravity(body); // leaves its mark
            first
        });
        contacts::before_step(world, first);
        if contacts::ON.load(Relaxed) {
            contacts::install(get::<usize>(world + WORLD_DISPATCHER));
        }
        let rest = REST.load(Relaxed);
        if rest || crowd.as_ref().is_some_and(|crowd| crowd.world == world) {
            // One more round after it was switched off: everybody wakes up in it.
            crowd.get_or_insert_with(Crowd::default).step(world, rest);
            if !rest {
                *crowd = None;
                PEOPLE.store(0, Relaxed);
                RESTING.store(0, Relaxed);
            }
        }
        if !contacts::ON.load(Relaxed) && contacts::release(get::<usize>(world + WORLD_DISPATCHER)) {
            contacts::forget();
            if !rest && !PAIRS.load(Relaxed) {
                release(world);
            }
        }
    }
    MICROS.store(began.elapsed().as_micros() as u32, Relaxed);
}

fn pairs_of(world: usize) -> Option<usize> {
    let base = unsafe { GetModuleHandleA(std::ptr::null()) } as usize;
    let pairs = peek::<usize>(peek::<usize>(world + WORLD_BROADPHASE)? + BROADPHASE_PAIRS)?;
    (peek::<usize>(pairs)? == base + exe::PAIRS_VTABLE).then_some(pairs)
}

fn our_step() -> usize {
    before_step as BeforeStep as usize
}
fn our_filter() -> usize {
    std::ptr::addr_of!(FILTER) as usize
}

/// Empties both places again.
fn release(world: usize) {
    if let Some(pairs) = pairs_of(world) {
        if peek(pairs + PAIRS_FILTER) == Some(our_filter()) {
            unsafe { ((pairs + PAIRS_FILTER) as *mut usize).write_volatile(0) };
        }
    }
    if peek(world + WORLD_BEFORE_STEP) == Some(our_step()) {
        unsafe { ((world + WORLD_BEFORE_STEP) as *mut usize).write_volatile(0) };
    }
    WORLD.store(0, Relaxed);
}

/// Bullet's world of the scene that is played.
#[cfg(not(feature = "selftest"))]
fn physics() -> Option<usize> {
    const SCENE_PHYSICS_WORLD: usize = 0x6588;
    let scene = crate::tweaks::editor_tools::world::scene()?;
    let world = peek::<usize>(scene + SCENE_PHYSICS_WORLD)?;
    (peek::<usize>(world + WORLD_SCENE)? == scene).then_some(world)
}
#[cfg(feature = "selftest")]
fn physics() -> Option<usize> {
    let world = usize::from_str_radix(std::fs::read_to_string("Z:\\tmp\\world.txt").ok()?.trim(), 16).ok()?;
    peek::<usize>(world + WORLD_SCENE).filter(|&scene| scene != 0).map(|_| world)
}

/// Puts our functions in. False if somebody else's are there.
fn install() -> Option<bool> {
    let base = unsafe { GetModuleHandleA(std::ptr::null()) } as usize;
    let world = physics().filter(|&world| peek::<usize>(world) == Some(base + exe::WORLD_VTABLE))?;
    let pairs = pairs_of(world)?;
    let (step, filter) = (peek::<usize>(world + WORLD_BEFORE_STEP)?, peek::<usize>(pairs + PAIRS_FILTER)?);
    if (step != 0 && step != our_step()) || (filter != 0 && filter != our_filter()) {
        return Some(false);
    }
    WORLD.store(world, Relaxed);
    if PAIRS.load(Relaxed) && filter == 0 {
        CLEAN.store(true, Relaxed);
        unsafe { ((pairs + PAIRS_FILTER) as *mut usize).write_volatile(our_filter()) };
    }
    if step == 0 {
        unsafe { ((world + WORLD_BEFORE_STEP) as *mut usize).write_volatile(our_step()) };
    }
    Some(true)
}

fn any_on() -> bool {
    PAIRS.load(Relaxed) || REST.load(Relaxed) || contacts::ON.load(Relaxed)
}

pub struct PhysicsTweak {
    looked: Option<Instant>,
    /// Another mod uses the same places.
    taken: bool,
}

impl TweakConfig for PhysicsTweak {
    const CONFIG_ID: &'static str = "physics_tweak";
}

impl Tweak for PhysicsTweak {
    fn new(builder: &mut TweakBuilder) -> anyhow::Result<Self> {
        builder.set_page(crate::menu::Page::Physics);
        builder
            .toggle("Keep contacts that don't change", Defaults::new(false, false))
            .tooltip(
                "The game works out from scratch where two things touch, several times per tick: turrets on their hull, a crew in its seats, NPCs on the floor.\n\
                 With this, that is only done once they moved half a millimetre against each other.\n\
                 Helps most with ships, crews and many NPCs, at sea too.",
            )
            .config_key("keep_contacts")
            .on_value_changed(|on| contacts::ON.store(on, Relaxed))
            .build()?;
        builder
            .toggle("Skip useless hitbox checks", Defaults::new(false, false))
            .tooltip(
                "The game checks every NPC's limbs against each other, and against those of the next NPC, several times per tick.\n\
                 Nothing uses the result. Shots still hit the same limbs.\n\
                 This is the big one, for NPCs that stand, walk or sit.",
            )
            .config_key("skip_hitbox_pairs")
            .on_value_changed(|on| {
                CLEAN.store(on, Relaxed);
                PAIRS.store(on, Relaxed);
            })
            .build()?;
        builder
            .toggle("Let NPCs rest while they stand still", Defaults::new(false, false))
            .tooltip(
                "The game works out the full balance of somebody who just stands there, several times per tick.\n\
                 With this, that is done every 16th time only, and at once when something pushes, hits or moves them.\n\
                 If the floor is taken away, they start to fall up to 0.1 seconds later.\n\
                 Does nothing for NPCs in or on a vehicle that moves.",
            )
            .config_key("rest")
            .on_value_changed(|on| REST.store(on, Relaxed))
            .build()?;
        Ok(Self { looked: None, taken: false })
    }

    fn constant_render(&mut self, _ui: &Ui) -> anyhow::Result<()> {
        if self.looked.is_some_and(|at| at.elapsed() < Duration::from_millis(250)) {
            return Ok(());
        }
        self.looked = Some(Instant::now());
        // Switched off, our functions take themselves out in the next step.
        if any_on() {
            self.taken = install() == Some(false);
        }
        Ok(())
    }

    fn render(&mut self, ui: &Ui) -> anyhow::Result<()> {
        ui.dummy([0., 6.]);
        if !any_on() {
            return Ok(());
        }
        if self.taken {
            ui.text_wrapped("Another mod already uses the same places in the physics engine, so this stays off.");
            return Ok(());
        }
        if WORLD.load(Relaxed) == 0 {
            ui.text_disabled("Starts once you are in a world.");
            return Ok(());
        }
        if contacts::STRANGE.load(Relaxed) {
            ui.text_wrapped("The contacts look different in this version of the game, so none are kept.");
        } else if contacts::ON.load(Relaxed) {
            let (kept, done) = (contacts::KEPT.load(Relaxed), contacts::DONE.load(Relaxed));
            ui.text_disabled(format!("{kept} of {} contact checks per tick were not needed.", kept + done));
        }
        if REST.load(Relaxed) {
            ui.text_disabled(format!(
                "{} NPCs loaded, {} at rest. Finding that out takes {} microseconds per step.",
                PEOPLE.load(Relaxed),
                RESTING.load(Relaxed),
                MICROS.load(Relaxed)
            ));
        }
        Ok(())
    }

    fn uninit(&mut self) -> anyhow::Result<()> {
        contacts::ON.store(false, Relaxed);
        PAIRS.store(false, Relaxed);
        REST.store(false, Relaxed);
        // The next step wakes everybody and empties both places. While the game is paused there is none.
        let began = Instant::now();
        while WORLD.load(Relaxed) != 0 && began.elapsed() < Duration::from_millis(500) {
            std::thread::sleep(Duration::from_millis(5));
        }
        let world = WORLD.load(Relaxed);
        if world != 0 {
            if physics() == Some(world) {
                before_step(world, 0.);
                anyhow::ensure!(
                    WORLD.load(Relaxed) == 0,
                    "another mod put itself before our function in the physics engine, so the overlay can't be unloaded now"
                );
            } else {
                WORLD.store(0, Relaxed);
            }
        }
        Ok(())
    }
}
