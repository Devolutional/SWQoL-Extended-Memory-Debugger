//! Keeps the contacts of two bodies that don't move against each other.
//!
//! Bullet works out where two bodies touch from scratch in every step, also for a turret on its hull, a crew in
//! its seats or a wheel on the ground. When the two have moved less than half a millimetre against each other, the answer
//! is the same: then only the places of the known points in the world are brought up to date, which is what Bullet
//! itself does with points it knows from the step before.
//!
//! Sensors are read by the game once per tick, but tested in each of its steps. Here only the last one counts.

use std::cell::UnsafeCell;
use std::sync::atomic::{AtomicBool, AtomicU32, AtomicUsize, Ordering::Relaxed};

use super::{get, set, BODY_FLAGS, BODY_KIND};

const DISPATCHER_NEAR: usize = 0x30;
const DISPATCHER_WANTS: usize = 5;
const ALGORITHM_CONTACTS: usize = 3;

const BODY_MATRIX: usize = 0x10;
const BODY_SHAPE: usize = 0x188;
/// Friction, bounce and the like: contacts take them over when they are made.
const BODY_MATERIAL: std::ops::Range<usize> = 0x1C0..0x1F0;
const NO_RESPONSE: i32 = 4;
const SOFT: i32 = 8;
const PROXY_ID: usize = 0x10;
const PROXY_LOW: usize = 0x20;
const PROXY_HIGH: usize = 0x40;
const SHAPE_TYPE: usize = 0x08;
const COMPOUND: i32 = 31;
const COMPOUND_REVISION: usize = 0x88;

const CONTACTS_BODY_A: usize = 0x5D0;
const CONTACTS_BODY_B: usize = 0x5D8;
const CONTACTS_COUNT: usize = 0x5E0;
const CONTACTS_REACH: usize = 0x5E8;
const POINTS: usize = 0x10;
const POINT_SIZE: usize = 0x170;
const POINT_LOCAL_A: usize = 0x00;
const POINT_LOCAL_B: usize = 0x20;
const POINT_WORLD_B: usize = 0x40;
const POINT_WORLD_A: usize = 0x60;
const POINT_NORMAL: usize = 0x80;
const POINT_DISTANCE: usize = 0xA0;

/// Metres two bodies may move against each other until their contacts are worked out again.
const SLACK: f64 = 0.0005;
const SLOTS: usize = 32_768;
/// Marks the number we keep in a pair as ours.
const OURS: usize = 0x5157 << 32;
/// Contacts whose layout is compared before any is kept.
const TO_CHECK: u32 = 200;

pub static ON: AtomicBool = AtomicBool::new(false);
/// The layout of the contacts is not what it should be, so nothing is kept.
pub static STRANGE: AtomicBool = AtomicBool::new(false);
pub static KEPT: AtomicU32 = AtomicU32::new(0);
pub static DONE: AtomicU32 = AtomicU32::new(0);
/// The function that was there before.
static BEFORE: AtomicUsize = AtomicUsize::new(0);
/// The dispatcher it was put in, 0 if none.
static IN: AtomicUsize = AtomicUsize::new(0);

type Vector = [f64; 3];
type Near = extern "system" fn(*mut Pair, usize, usize);

/// An entry of Bullet's list of pairs. The last number is free for use, and 0 in a new pair.
#[repr(C)]
struct Pair {
    proxies: [usize; 2],
    algorithm: usize,
    info: usize,
}

/// Bullet's list, as it fills it.
#[repr(C)]
struct List {
    _allocator: u32,
    count: i32,
    capacity: i32,
    _pad: u32,
    data: *mut usize,
    owned: bool,
}

#[derive(Clone, Copy, Default)]
struct Slot {
    used: bool,
    stamp: u32,
    ids: [i32; 2],
    algorithm: usize,
    shapes: [usize; 2],
    revisions: [i32; 2],
    material: [u64; 2],
    /// The smaller body as the bigger one sees it, when the contacts were worked out.
    turn: [Vector; 3],
    place: Vector,
    /// How the first body stood when the contacts were last brought up to date.
    stood: [Vector; 3],
}

struct Keeper {
    world: usize,
    slots: Vec<Slot>,
    free: Vec<u32>,
    contacts: Vec<usize>,
    stamp: u32,
    step: u32,
    steps: u32,
    kept: u32,
    done: u32,
    checked: u32,
}

struct OnPhysicsThread(UnsafeCell<Option<Keeper>>);
unsafe impl Sync for OnPhysicsThread {}
static KEEPER: OnPhysicsThread = OnPhysicsThread(UnsafeCell::new(None));

impl Keeper {
    fn new(world: usize) -> Self {
        Self {
            world,
            slots: vec![Slot::default(); SLOTS],
            free: (1..SLOTS as u32).rev().collect(),
            contacts: vec![0; 8192],
            stamp: 0,
            step: 0,
            steps: 1,
            kept: 0,
            done: 0,
            checked: 0,
        }
    }
}

/// Columns are the axes of the world as the body sees them: `turn[row][column]` as in Bullet.
unsafe fn turn(body: usize) -> [Vector; 3] {
    [0, 0x20, 0x40].map(|row| get::<Vector>(body + BODY_MATRIX + row))
}
unsafe fn place(body: usize) -> Vector {
    get(body + BODY_MATRIX + 0x60)
}
fn dot(a: Vector, b: Vector) -> f64 {
    a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
}
fn minus(a: Vector, b: Vector) -> Vector {
    std::array::from_fn(|i| a[i] - b[i])
}
fn apply(turn: &[Vector; 3], v: Vector) -> Vector {
    turn.map(|row| dot(row, v))
}
fn column(m: &[Vector; 3], i: usize) -> Vector {
    [m[0][i], m[1][i], m[2][i]]
}

/// `b` as `a` sees it.
unsafe fn relative(a: usize, b: usize) -> ([Vector; 3], Vector) {
    let (ta, tb) = (turn(a), turn(b));
    let away = minus(place(b), place(a));
    (
        std::array::from_fn(|i| std::array::from_fn(|j| dot(column(&ta, i), column(&tb, j)))),
        std::array::from_fn(|i| dot(column(&ta, i), away)),
    )
}

unsafe fn radius(proxy: usize) -> f64 {
    let size = minus(get(proxy + PROXY_HIGH), get(proxy + PROXY_LOW));
    dot(size, size).sqrt() / 2.
}

unsafe fn revision(shape: usize) -> i32 {
    if get::<i32>(shape + SHAPE_TYPE) == COMPOUND { get(shape + COMPOUND_REVISION) } else { 0 }
}

unsafe fn material(body: usize) -> u64 {
    BODY_MATERIAL.step_by(8).fold(u64::from(get::<u32>(body + BODY_FLAGS)), |hash, at| {
        let hash = (hash ^ get::<u64>(body + at)).wrapping_mul(0x9E37_79B9_7F4A_7C15);
        hash ^ (hash >> 29)
    })
}

/// Brings known points up to date. False if one of them came apart: then all has to be worked out.
unsafe fn refresh(contacts: usize, turned: &[Vector; 3]) -> bool {
    let count = get::<i32>(contacts + CONTACTS_COUNT);
    if count == 0 {
        return true;
    }
    if !(1..=4).contains(&count) {
        return false;
    }
    let (a, b) = (get::<usize>(contacts + CONTACTS_BODY_A), get::<usize>(contacts + CONTACTS_BODY_B));
    let (turn_a, turn_b, place_a, place_b) = (turn(a), turn(b), place(a), place(b));
    let reach = get::<f64>(contacts + CONTACTS_REACH);
    for index in 0..count as usize {
        let point = contacts + POINTS + index * POINT_SIZE;
        let at = |turn: &[Vector; 3], place: Vector, local: usize| {
            let v = apply(turn, get(point + local));
            std::array::from_fn(|i| v[i] + place[i])
        };
        let (on_a, on_b): (Vector, Vector) = (at(&turn_a, place_a, POINT_LOCAL_A), at(&turn_b, place_b, POINT_LOCAL_B));
        let normal = apply(turned, get(point + POINT_NORMAL));
        let distance = dot(minus(on_a, on_b), normal);
        let aside: Vector = std::array::from_fn(|i| on_b[i] - (on_a[i] - normal[i] * distance));
        if !(distance <= reach && dot(aside, aside) <= reach * reach) {
            return false;
        }
        set(point + POINT_WORLD_A, on_a);
        set(point + POINT_WORLD_B, on_b);
        set(point + POINT_NORMAL, normal);
        set(point + POINT_DISTANCE, distance);
    }
    true
}

/// Whether contacts Bullet just made look the way we read them.
unsafe fn as_expected(contacts: usize) -> bool {
    let count = get::<i32>(contacts + CONTACTS_COUNT);
    if !(0..=4).contains(&count) {
        return false;
    }
    let (a, b) = (get::<usize>(contacts + CONTACTS_BODY_A), get::<usize>(contacts + CONTACTS_BODY_B));
    (0..count as usize).all(|index| {
        let point = contacts + POINTS + index * POINT_SIZE;
        let near = |body: usize, local: usize, world: usize| {
            let v = apply(&turn(body), get(point + local));
            let off: Vector = std::array::from_fn(|i| v[i] + place(body)[i] - get::<Vector>(point + world)[i]);
            dot(off, off) < 1e-6
        };
        let normal = get::<Vector>(point + POINT_NORMAL);
        near(a, POINT_LOCAL_A, POINT_WORLD_A) && near(b, POINT_LOCAL_B, POINT_WORLD_B) && (dot(normal, normal) - 1.).abs() < 1e-3
    })
}

/// The contacts an algorithm holds, into our own list, so Bullet never has to make room.
unsafe fn contacts_of(algorithm: usize, into: &mut Vec<usize>) -> usize {
    let mut list = List { _allocator: 0, count: 0, capacity: into.len() as i32, _pad: 0, data: into.as_mut_ptr(), owned: false };
    let all: extern "system" fn(usize, *mut List) = std::mem::transmute(get::<usize>(get::<usize>(algorithm) + ALGORITHM_CONTACTS * 8));
    all(algorithm, &mut list);
    if list.data == into.as_mut_ptr() { list.count.max(0) as usize } else { usize::MAX }
}

fn before() -> Near {
    unsafe { std::mem::transmute(BEFORE.load(Relaxed)) }
}

/// Called by Bullet for each pair in each step.
extern "system" fn near(pair: *mut Pair, dispatcher: usize, info: usize) {
    let keeper = unsafe { &mut *KEEPER.0.get() };
    match keeper {
        Some(keeper) if ON.load(Relaxed) && !STRANGE.load(Relaxed) => unsafe { keeper.pair(pair, dispatcher, info) },
        _ => before()(pair, dispatcher, info),
    }
}

impl Keeper {
    unsafe fn pair(&mut self, pair: *mut Pair, dispatcher: usize, info: usize) {
        let bodies = (*pair).proxies.map(|proxy| get::<usize>(proxy));
        let ids = (*pair).proxies.map(|proxy| get::<i32>(proxy + PROXY_ID));
        let mut slot = (*pair).info ^ OURS;
        if slot == 0 || slot >= SLOTS || !self.slots[slot].used || self.slots[slot].ids != ids {
            slot = 0;
        } else {
            self.slots[slot].stamp = self.stamp;
        }
        let wants: extern "system" fn(usize, usize, usize) -> bool =
            std::mem::transmute(get::<usize>(get::<usize>(dispatcher) + DISPATCHER_WANTS * 8));
        if !wants(dispatcher, bodies[0], bodies[1]) {
            return; // as Bullet does
        }
        if slot != 0 && (*pair).algorithm != 0 && self.slots[slot].algorithm == (*pair).algorithm {
            let sensor = bodies.iter().any(|body| get::<i32>(body + BODY_FLAGS) & NO_RESPONSE != 0);
            if (sensor && self.step + 1 < self.steps) || self.keep(slot, bodies, (*pair).proxies) {
                self.kept += 1;
                return;
            }
        }
        before()(pair, dispatcher, info);
        self.done += 1;
        self.remember(slot, &mut *pair, bodies, ids);
    }

    unsafe fn keep(&mut self, slot: usize, bodies: [usize; 2], proxies: [usize; 2]) -> bool {
        let known = self.slots[slot];
        let shapes = bodies.map(|body| get::<usize>(body + BODY_SHAPE));
        if shapes != known.shapes || shapes.map(|shape| revision(shape)) != known.revisions || bodies.map(|body| material(body)) != known.material {
            return false;
        }
        let radii = proxies.map(|proxy| radius(proxy));
        let (big, small) = if radii[0] >= radii[1] { (0, 1) } else { (1, 0) };
        let (turned, moved) = relative(bodies[big], bodies[small]);
        let shift = minus(moved, known.place);
        let twist: f64 = (0..3).map(|i| minus(turned[i], known.turn[i])).map(|row| dot(row, row)).sum();
        // The furthest any point of the smaller body can have moved.
        if !(dot(shift, shift).sqrt() + (twist / 2.).sqrt() * radii[small] < SLACK) {
            return false;
        }
        let stands = turn(bodies[0]);
        let since: [Vector; 3] = std::array::from_fn(|i| std::array::from_fn(|j| dot(stands[i], known.stood[j])));
        let count = contacts_of(known.algorithm, &mut self.contacts);
        if count > self.contacts.len() || !self.contacts[..count].iter().all(|&contacts| refresh(contacts, &since)) {
            return false;
        }
        self.slots[slot].stood = stands;
        true
    }

    unsafe fn remember(&mut self, slot: usize, pair: &mut Pair, bodies: [usize; 2], ids: [i32; 2]) {
        let algorithm = pair.algorithm;
        if algorithm == 0 || bodies.iter().any(|body| get::<i32>(body + BODY_KIND) & SOFT != 0) {
            return; // ropes change without moving
        }
        if self.checked < TO_CHECK {
            let count = contacts_of(algorithm, &mut self.contacts);
            if count > self.contacts.len() || !self.contacts[..count].iter().all(|&contacts| as_expected(contacts)) {
                STRANGE.store(true, Relaxed);
                return;
            }
            self.checked += count as u32;
        }
        let slot = if slot != 0 {
            slot
        } else {
            let Some(free) = self.free.pop() else { return };
            pair.info = free as usize | OURS;
            free as usize
        };
        let radii = pair.proxies.map(|proxy| radius(proxy));
        let (big, small) = if radii[0] >= radii[1] { (0, 1) } else { (1, 0) };
        let (turned, moved) = relative(bodies[big], bodies[small]);
        let shapes = bodies.map(|body| get::<usize>(body + BODY_SHAPE));
        self.slots[slot] = Slot {
            used: true,
            stamp: self.stamp,
            ids,
            algorithm,
            shapes,
            revisions: shapes.map(|shape| revision(shape)),
            material: bodies.map(|body| material(body)),
            turn: turned,
            place: moved,
            stood: turn(bodies[0]),
        };
    }
}

/// `first`: Bullet has not made a step in this tick yet.
pub unsafe fn before_step(world: usize, first: bool) {
    let keeper = &mut *KEEPER.0.get();
    if !ON.load(Relaxed) {
        return;
    }
    if keeper.as_ref().is_none_or(|keeper| keeper.world != world) {
        *keeper = Some(Keeper::new(world));
    }
    let keeper = keeper.as_mut().unwrap();
    keeper.stamp = keeper.stamp.wrapping_add(1);
    if first {
        // As many steps as in the tick before.
        keeper.steps = keeper.step + 1;
        keeper.step = 0;
        KEPT.store(std::mem::take(&mut keeper.kept), Relaxed);
        DONE.store(std::mem::take(&mut keeper.done), Relaxed);
    } else {
        keeper.step += 1;
    }
    if keeper.stamp % 64 == 0 {
        for (index, slot) in keeper.slots.iter_mut().enumerate().skip(1) {
            if slot.used && keeper.stamp.wrapping_sub(slot.stamp) > 8 {
                slot.used = false;
                keeper.free.push(index as u32);
            }
        }
    }
}

fn ours() -> usize {
    near as Near as usize
}

/// Puts our function before the one that is there. Only while no pair is worked on.
pub unsafe fn install(dispatcher: usize) {
    // Once per world: somebody else may have come before ours since, and calls it.
    if IN.swap(dispatcher, Relaxed) != dispatcher {
        let there = get::<usize>(dispatcher + DISPATCHER_NEAR);
        if there != ours() {
            BEFORE.store(there, Relaxed);
            set(dispatcher + DISPATCHER_NEAR, ours());
        }
    }
}

/// False if something else put itself before ours, which then has to stay.
pub unsafe fn release(dispatcher: usize) -> bool {
    if IN.load(Relaxed) != dispatcher {
        return true;
    }
    if get::<usize>(dispatcher + DISPATCHER_NEAR) != ours() {
        return false;
    }
    set(dispatcher + DISPATCHER_NEAR, BEFORE.load(Relaxed));
    IN.store(0, Relaxed);
    true
}

/// Frees the memory. Not while a step runs.
pub unsafe fn forget() {
    *KEEPER.0.get() = None;
}

