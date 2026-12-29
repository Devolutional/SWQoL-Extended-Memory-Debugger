//! Center of lift and fluid weight, worked out the way the game does it.
//!
//! The game builds the outer skin of each body from the "buoyancy surfaces" of its blocks, applies
//! air forces to that skin and separate ones to wings and fins, and lets tank contents push down
//! on the body. Everything here is a copy of those rules (v1.15.33) working on plain data, so it
//! can run on a worker thread. `selftest.rs` compares it with a running server.

use std::collections::{BTreeMap, HashMap, HashSet, VecDeque};

use super::faces::{CENTERS, DIRECTIONS, EDGES, HALF};
use super::game::VOXEL;
use super::transform_capture::Point;
use super::Matrix;

const FACES: usize = 58;
const UNIT: Matrix = [1, 0, 0, 0, 1, 0, 0, 0, 1];

/// Fluid units are 10 litres. One voxel holds 15.625 l.
const VOXEL_VOLUME: f64 = 1.5625;
/// Fluids start 1% short of the volume.
const FILL: f64 = 0.99;
/// Gas tanks are filled to 60 atm; an empty tank keeps air at 1 atm.
const ATMOSPHERES: f64 = 60.;

const AIR_THRESHOLD: f64 = 15.;
const AIR_CAP: f64 = 50.;

#[derive(Clone, Copy, PartialEq)]
pub struct Surface {
    pub cell: Point,
    pub side: i32,
    pub matrix: Matrix,
    pub shape: i32,
}

#[derive(Clone, Copy, PartialEq)]
pub struct Fin {
    pub area: f32,
    pub axis: [f32; 3],
    pub normal: [f32; 3],
    /// Resting angle, halfway between the limits.
    pub angle: f32,
    pub wing: bool,
}

/// The panel that closes a door frame.
#[derive(Clone, Copy, PartialEq)]
pub struct Door {
    pub normal: Point,
    pub side: Point,
    pub up: Point,
    pub reach: [i32; 2],
    pub base: Point,
}

#[derive(Clone, Copy, PartialEq, Default)]
pub enum Fluid {
    #[default]
    None,
    /// Prefab tank for liquids, volume in fluid units.
    Tank(f64),
    /// Prefab bottle for compressed gas.
    Bottle(f64),
    /// Fills the closed space it looks into.
    Spawner,
}

/// What a block definition contributes.
#[derive(Clone, PartialEq, Default)]
pub struct Geometry {
    pub surfaces: Vec<Surface>,
    /// Mirrored axes of the placed variant.
    pub mirror: [i32; 3],
    pub fin: Option<Fin>,
    pub door: Option<Door>,
    pub fluid: Fluid,
    /// A pipe, which joins all its openings.
    pub pipe: bool,
    /// Where pipes connect, as cell and side: every end of a pipe, or the fluid ports of a block.
    pub openings: Vec<(Point, i32)>,
    /// Cells that a pipe passes through, and its open sides: -x, -y, -z, +x, +y, +z.
    pub open: Vec<(Point, u32)>,
    pub plumbing: super::pipes::Plumbing,
}

#[derive(Clone, PartialEq)]
pub struct Part {
    pub geometry: usize,
    pub position: Point,
    pub matrix: Matrix,
    /// Fluid type and fill (0..1) it spawns with.
    pub contents: (i32, f32),
}

#[derive(Clone, PartialEq, Default)]
pub struct Input {
    pub geometry: Vec<Geometry>,
    /// Dry mass and parts of each body.
    pub bodies: Vec<(f64, Vec<Part>)>,
    /// Bodies that a flexible ammo belt holds together. Other wires don't: the game splits such bodies.
    pub belts: Vec<(usize, usize)>,
}

/// Positions are metres in vehicle space.
#[derive(Clone)]
pub struct Wing {
    position: [f64; 3],
    normal: [f64; 3],
    /// Direction the block is meant to fly in, for real wings.
    heading: Option<[f64; 3]>,
    /// Force per unit of speed, before the speed-dependent part.
    strength: f64,
}

/// Air-facing skin of one body, summed per face type.
#[derive(Clone)]
pub struct Hull {
    pub area: [f64; FACES],
    pub center: [[f64; 3]; FACES],
    pub faces: usize,
    pub wings: Vec<Wing>,
}

#[derive(Clone, Copy, PartialEq, Debug)]
pub struct Weight {
    pub body: usize,
    pub mass: f64,
    /// Metres, vehicle space.
    pub position: [f64; 3],
}

#[derive(Clone, Default)]
pub struct Flight {
    pub hulls: Vec<Hull>,
    pub fluids: Vec<Weight>,
    /// Weight of the fluid that moves from prefab tanks into pipes, where the game doesn't weigh it.
    pub piped: f64,
    pub tanks: usize,
    /// Fluid spawners whose space is not closed; the game leaves those empty.
    pub open_tanks: usize,
    /// What pushes water away, by height in voxels: x, first and last z, and the mass that carries.
    pub layers: BTreeMap<i32, Vec<([i32; 3], f64, usize)>>,
    pub pipes: Vec<super::pipes::Run>,
    /// For every body the lowest one it hangs together with.
    pub assemblies: Vec<usize>,
    pub afloat: Option<Afloat>,
}

fn add(a: Point, b: Point) -> Point {
    [a[0] + b[0], a[1] + b[1], a[2] + b[2]]
}

fn apply(m: &Matrix, v: Point) -> Point {
    std::array::from_fn(|axis| v[0] * m[axis] + v[1] * m[3 + axis] + v[2] * m[6 + axis])
}

fn apply_f(m: &Matrix, v: [f64; 3]) -> [f64; 3] {
    std::array::from_fn(|axis| (0..3).map(|i| v[i] * f64::from(m[i * 3 + axis])).sum())
}

/// `inner`, then `outer`.
fn combine(outer: &Matrix, inner: &Matrix) -> Matrix {
    let mut result = [0; 9];
    for row in 0..3 {
        let turned = apply(outer, [inner[row * 3], inner[row * 3 + 1], inner[row * 3 + 2]]);
        result[row * 3..row * 3 + 3].copy_from_slice(&turned);
    }
    result
}

/// The game ignores the surfaces of stretched blocks.
fn is_rotation(m: &Matrix) -> bool {
    (0..3).all(|i| {
        (0..3).map(|j| m[i * 3 + j].abs()).sum::<i32>() == 1
            && (0..3).map(|j| m[j * 3 + i].abs()).sum::<i32>() == 1
    })
}

pub fn dot(a: [f64; 3], b: [f64; 3]) -> f64 {
    a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
}

fn direction(face: usize) -> Point {
    DIRECTIONS[face].map(i32::from)
}

fn opposite(face: usize) -> usize {
    match face {
        10 => 23,
        11 => 22,
        12 | 13 => 37 - face,
        14 | 15 => 41 - face,
        22 => 11,
        23 => 10,
        24 | 25 => 37 - face,
        26 | 27 => 41 - face,
        0..=29 => face ^ 1,
        30..=35 => face + 6,
        36..=41 => face - 6,
        42..=49 => face + 8,
        _ => face - 8,
    }
}

fn area(face: usize) -> f64 {
    match face {
        0..=5 => 0.0625,
        6..=29 => 0.015_625,
        30..=41 => 0.125,
        _ => 0.5 * 0.5 * 0.125f64.sqrt(),
    }
}

/// Skin faces found in each cell, one bit per face type.
#[derive(Default)]
struct Skin {
    cells: HashMap<Point, u64>,
    seed: Option<Point>,
    diagonal: Vec<(Point, &'static [(u8, u8)])>,
    /// Open sides of the pipes in each cell, as face types.
    pipes: HashMap<Point, u8>,
}

type Shell = HashMap<Point, u64>;

fn neighbour(cell: Point, step: u8) -> Point {
    let step = i32::from(step);
    add(cell, [step / 9 - 1, step / 3 % 3 - 1, step % 3 - 1])
}

impl Skin {
    /// A square that shares its cell with a half square on the same side becomes four quarters.
    fn split(&mut self, cell: Point, face: usize) {
        if face >= 30 {
            return;
        }
        let Some(mask) = self.cells.get_mut(&cell) else { return };
        let side = face % 6;
        let quarters = (1 << (6 + side)) | (1 << (12 + side)) | (1 << (18 + side)) | (1 << (24 + side));
        if face < 6 {
            if *mask & quarters != 0 {
                *mask = *mask & !(1 << side) | quarters;
            }
        } else if *mask & (1 << side) != 0 {
            *mask = *mask & !(1 << side) | quarters;
        }
    }

    fn put(&mut self, cell: Point, face: usize) {
        *self.cells.entry(cell).or_default() |= 1 << face;
        self.split(cell, face);
        self.diagonal.extend(EDGES[face].iter().filter(|e| e.0).map(|e| (cell, e.1)));
        if self.seed.is_none() && DIRECTIONS[face][2] < 0 {
            self.seed = Some(cell);
        }
    }

    /// Both sides of a surface.
    fn insert(&mut self, cell: Point, face: usize) {
        self.put(cell, face);
        let behind = if face < 30 { add(cell, direction(face)) } else { cell };
        self.put(behind, opposite(face));
    }

    fn finish(&mut self) {
        for (cell, next) in std::mem::take(&mut self.diagonal) {
            for &(step, face) in next {
                if (6..30).contains(&face) {
                    self.split(neighbour(cell, step), usize::from(face));
                }
            }
        }
    }

    fn has(&self, cell: Point, face: usize) -> bool {
        self.cells.get(&cell).is_some_and(|mask| mask & (1 << face) != 0)
    }

    /// Faces at the far ends of the pipes that start in front of a face.
    fn beyond(&self, cell: Point, face: usize) -> Vec<(Point, usize)> {
        let mut found = Vec::new();
        if face >= 30 || self.pipes.is_empty() {
            return found;
        }
        let way = direction(face);
        let mut seen = vec![add(cell, way)];
        let mut open = VecDeque::from([(seen[0], way, false)]);
        while let Some((cell, way, inside)) = open.pop_front() {
            let Some(back) = (0..6).find(|&side| direction(opposite(side)) == way) else { break };
            if inside {
                if let Some(face) = (0..5).map(|i| back + i * 6).find(|&face| self.has(cell, face)) {
                    found.push((cell, face));
                    continue;
                }
            }
            let Some(&sides) = self.pipes.get(&cell).filter(|sides| **sides & (1 << back) != 0) else { continue };
            for side in (0..6).filter(|side| *side != back && sides & (1 << side) != 0) {
                let next = add(cell, direction(side));
                if !seen.contains(&next) {
                    seen.push(next);
                    open.push_back((next, direction(side), true));
                }
            }
        }
        found
    }

    /// Everything connected to one face, edge by edge, and through pipes.
    fn trace(&self, cell: Point, face: usize) -> Shell {
        let mut shell = Shell::from([(cell, 1 << face)]);
        let mut open = vec![(cell, face)];
        while let Some((cell, face)) = open.pop() {
            for (cell, face) in self.beyond(cell, face) {
                let mask = shell.entry(cell).or_default();
                if *mask & (1 << face) == 0 {
                    *mask |= 1 << face;
                    open.push((cell, face));
                }
            }
            for (_, next) in EDGES[face] {
                let found = next
                    .iter()
                    .map(|&(step, face)| (neighbour(cell, step), usize::from(face)))
                    .find(|&(cell, face)| self.has(cell, face));
                if let Some((cell, face)) = found {
                    let mask = shell.entry(cell).or_default();
                    if *mask & (1 << face) == 0 {
                        *mask |= 1 << face;
                        open.push((cell, face));
                    }
                }
            }
        }
        shell
    }

    /// The skin the air touches: found by looking along +Z at the first surface placed.
    fn outside(&self) -> Shell {
        let Some(seed) = self.seed else { return Shell::new() };
        let depth = self.cells.keys().map(|cell| cell[2]);
        let (near, far) = (depth.clone().min().unwrap_or(0), depth.max().unwrap_or(0));
        (near..=far)
            .map(|z| [seed[0], seed[1], z])
            .find_map(|cell| {
                let mask = *self.cells.get(&cell)?;
                (0..FACES)
                    .find(|&face| mask & (1 << face) != 0 && DIRECTIONS[face][2] < 0)
                    .map(|face| self.trace(cell, face))
            })
            .unwrap_or_default()
    }
}

/// Face types of a surface that points along `normal`.
fn faces_of(matrix: &Matrix, shape: i32, normal: Point) -> Vec<usize> {
    let find = |from: usize, to: usize| (from..to).find(|&face| direction(face) == normal);
    match shape {
        1 | 4 | 5 => find(0, 6).into_iter().collect(),
        2 => find(0, 6)
            .map(|side| {
                let half = HALF[side];
                let along = |row: usize| (0..3).map(|i| half[i] * matrix[row * 3 + i]).sum::<i32>();
                let (a, b) = match (along(2), along(0)) {
                    (-1, _) => (6, 12),
                    (1, _) => (18, 24),
                    (_, 1) => (12, 18),
                    _ => (24, 6),
                };
                vec![a + side, b + side]
            })
            .unwrap_or_default(),
        6 => find(30, 42).into_iter().collect(),
        7 => find(42, 50).into_iter().collect(),
        8 => find(50, 58).into_iter().collect(),
        _ => Vec::new(),
    }
}

fn normal_of(surface: &Surface) -> Option<Point> {
    Some(match surface.shape {
        0..=5 | 9..=20 => direction(usize::try_from(surface.side).ok().filter(|s| *s < 6).unwrap_or(0)),
        6 => apply(&surface.matrix, [0, 1, 1]),
        7 | 8 => apply(&surface.matrix, [-1, 1, 1]),
        _ => return None,
    })
}

fn skin(input: &Input, parts: &[Part]) -> Skin {
    let mut skin = Skin::default();
    for part in parts.iter().filter(|part| is_rotation(&part.matrix)) {
        for surface in &input.geometry[part.geometry].surfaces {
            let Some(normal) = normal_of(surface) else { continue };
            let cell = add(part.position, apply(&part.matrix, surface.cell));
            let turned = combine(&part.matrix, &surface.matrix);
            for face in faces_of(&turned, surface.shape, apply(&part.matrix, normal)) {
                skin.insert(cell, face);
            }
        }
        for (cell, sides) in &input.geometry[part.geometry].open {
            let cell = add(part.position, apply(&part.matrix, *cell));
            for (bit, way) in [[-1, 0, 0], [0, -1, 0], [0, 0, -1], [1, 0, 0], [0, 1, 0], [0, 0, 1]].into_iter().enumerate() {
                if sides & (1 << bit) != 0 {
                    let way = apply(&part.matrix, way);
                    if let Some(side) = (0..6).find(|&side| direction(side) == way) {
                        *skin.pipes.entry(cell).or_default() |= 1 << side;
                    }
                }
            }
        }
    }
    for part in parts {
        let Some(door) = input.geometry[part.geometry].door else { continue };
        let mirror = input.geometry[part.geometry].mirror;
        let [normal, side, up, base] = [door.normal, door.side, door.up, door.base]
            .map(|v| apply(&part.matrix, std::array::from_fn(|i| v[i] * mirror[i])));
        let Some(&face) = faces_of(&UNIT, 1, normal).first() else { continue };
        for i in 0..=door.reach[0].min(255) {
            for j in 0..=door.reach[1].min(255) {
                let offset = std::array::from_fn(|k| base[k] + side[k] * i + up[k] * j);
                skin.insert(add(part.position, offset), face);
            }
        }
    }
    skin.finish();
    skin
}

/// Visits the cells inside a closed shell. Walks each column along Z and counts half cells, like
/// the game.
fn inside(shell: &Shell, mut visit: impl FnMut(Point, f64)) {
    let bits = |face: &dyn Fn(usize) -> bool| -> u64 {
        (0..FACES).filter(|&f| face(f)).map(|f| 1 << f).sum()
    };
    let enters = bits(&|f| f < 30 && f % 6 == 4);
    let leaves = bits(&|f| f < 30 && f % 6 == 5);
    let closes = bits(&|f| f >= 30 && DIRECTIONS[f][2] < 0);
    let opens = bits(&|f| f >= 30 && DIRECTIONS[f][2] > 0);

    let mut columns: HashMap<(i32, i32), (i32, i32)> = HashMap::new();
    for &[x, y, z] in shell.keys() {
        let span = columns.entry((x, y)).or_insert((z, z));
        *span = (span.0.min(z), span.1.max(z));
    }
    for ((x, y), (near, far)) in columns {
        let mask = |z: i32| shell.get(&[x, y, z]).copied().unwrap_or(0);
        let mut within = false;
        for z in near - 1..=far + 1 {
            within |= mask(z - 1) & enters != 0;
            let mut part = if within { 0.5 } else { 0. };
            within &= mask(z) & closes == 0;
            within |= mask(z) & opens != 0;
            if within {
                part += 0.5;
            }
            within &= mask(z + 1) & leaves == 0;
            if part > 0. {
                visit([x, y, z], part);
            }
        }
    }
}

/// How the vehicle sits in calm water. Angles in degrees, heights in voxels.
#[derive(Clone, Copy, PartialEq, Debug)]
pub struct Afloat {
    pub weighs: f64,
    /// What the hull holds up when all of it is under water.
    pub carries: f64,
    /// Height of the water while it is level, None if it sinks.
    pub line: Option<f64>,
    pub low: f64,
    /// To the right.
    pub lean: f64,
    /// Nose up.
    pub trim: f64,
}

impl Afloat {
    pub fn upright(&self) -> bool {
        self.lean.abs() < 60. && self.trim.abs() < 60.
    }

    pub fn verdict(&self) -> String {
        if self.line.is_none() {
            return if self.carries < 0.05 * self.weighs { "sinks, no closed hull" } else { "sinks, too heavy" }.to_owned();
        }
        if !self.upright() {
            return "floats, but turns over".to_owned();
        }
        let part = |angle: f64, up: &str, down: &str| {
            (angle.abs() >= 1.).then(|| format!("{:.0}° {}", angle.abs(), if angle > 0. { up } else { down }))
        };
        let tilt: Vec<_> = [part(self.lean, "to the right", "to the left"), part(self.trim, "nose up", "nose down")].into_iter().flatten().collect();
        if tilt.is_empty() { "floats level".to_owned() } else { format!("floats, {}", tilt.join(", ")) }
    }
}

/// How far a hull turns until the water holds it: to its +X side (`axis` 0) or its +Z side (2). 180 when nothing holds it.
#[allow(clippy::cast_possible_truncation, clippy::cast_sign_loss, clippy::cast_precision_loss)]
fn rest(cells: &[([f64; 3], f64)], mass: f64, center: [f64; 3], axis: usize) -> f64 {
    let points: Vec<[f64; 3]> = cells.iter().map(|(at, part)| [at[axis] - center[axis], at[1] - center[1], *part]).collect();
    let reach = points.iter().map(|p| p[0].hypot(p[1])).fold(1., f64::max);
    let step = (reach / 2000.).max(0.25);
    let mut bins = vec![[0.; 2]; (reach * 2. / step) as usize + 4];
    // Sideways distance from the middle of the water it pushes away to the weight: above 0 turns it further.
    let mut pull = |degrees: f64| {
        let (sin, cos) = degrees.to_radians().sin_cos();
        bins.fill([0.; 2]);
        let last = bins.len() - 1;
        for [a, y, part] in &points {
            let bin = &mut bins[(((y * cos - a * sin + reach) / step) as usize + 1).min(last)];
            bin[0] += part;
            bin[1] += part * (a * cos + y * sin);
        }
        let (mut left, mut side) = (mass, 0.);
        for [part, moment] in bins.iter().filter(|bin| bin[0] > 0.) {
            let share = (left / part).min(1.);
            side += moment * share;
            left -= part * share;
            if left <= 0. {
                break;
            }
        }
        -side / mass
    };
    let (right, left) = (pull(0.5), -pull(-0.5));
    if right <= 0. && left <= 0. {
        return 0.;
    }
    let way = if right > left { 1. } else { -1. };
    let mut angle = 0.5;
    while angle < 180. && pull(angle * way) * way > 0. {
        angle += if angle < 10. { 0.5 } else { 1. };
    }
    if angle >= 180. {
        return 180. * way;
    }
    let (mut low, mut high) = (angle - 1., angle);
    for _ in 0..6 {
        let middle = f64::midpoint(low, high);
        if pull(middle * way) * way > 0. { low = middle } else { high = middle }
    }
    high * way
}

/// Visits the cells of a body, blocks included, from its outer skin. There the walls belong to the
/// body itself and point outwards.
fn body(skin: &Shell, mut visit: impl FnMut(Point, f64)) {
    let bits = |face: &dyn Fn(usize) -> bool| -> u64 {
        (0..FACES).filter(|&f| face(f)).map(|f| 1 << f).sum()
    };
    let back = bits(&|f| f < 30 && f % 6 == 4);
    let front = bits(&|f| f < 30 && f % 6 == 5);
    let front_slope = bits(&|f| f >= 30 && DIRECTIONS[f][2] < 0);
    let back_slope = bits(&|f| f >= 30 && DIRECTIONS[f][2] > 0);
    let mut columns: BTreeMap<(i32, i32), Vec<(i32, u64)>> = BTreeMap::new();
    for (&[x, y, z], &mask) in skin {
        columns.entry((x, y)).or_default().push((z, mask));
    }
    for ((x, y), mut walls) in columns {
        walls.sort_unstable();
        let (mut within, mut next) = (false, i32::MAX);
        for (z, mask) in walls {
            if within {
                (next..z).for_each(|z| visit([x, y, z], 1.));
            }
            within |= mask & front != 0;
            let mut part = if within { 0.5 } else { 0. };
            within = (within || mask & front_slope != 0) && mask & back_slope == 0;
            if within {
                part += 0.5;
            }
            within &= mask & back == 0;
            if part > 0. {
                visit([x, y, z], part);
            }
            next = z + 1;
        }
    }
}

/// Fluid units inside a closed shell and their center in metres.
fn volume(shell: &Shell) -> (f64, [f64; 3]) {
    let (mut total, mut moment) = (0., [0.; 3]);
    inside(shell, |cell, part| {
        total += part * VOXEL_VOLUME;
        for (sum, at) in moment.iter_mut().zip(cell) {
            *sum += part * VOXEL_VOLUME * f64::from(at) * VOXEL;
        }
    });
    (total, moment.map(|v| if total > 0. { v / total } else { 0. }))
}

/// Air, exhaust, steam and the pure gases; everything else is a liquid.
fn is_gas(kind: i32) -> bool {
    matches!(kind, 3 | 4 | 7 | 10 | 11 | 12)
}

fn metres(cell: Point) -> [f64; 3] {
    cell.map(|v| f64::from(v) * VOXEL)
}

fn wing(fin: &Fin, geometry: &Geometry, part: &Part, body_mass: f64) -> Wing {
    let axis = fin.axis.map(f64::from);
    let (sin, cos) = f64::from(fin.angle).sin_cos();
    // Rodrigues' rotation around the hinge, then the block's own orientation.
    let turn = |v: [f64; 3]| {
        let along = dot(axis, v) * (1. - cos);
        let cross = [
            axis[1] * v[2] - axis[2] * v[1],
            axis[2] * v[0] - axis[0] * v[2],
            axis[0] * v[1] - axis[1] * v[0],
        ];
        apply_f(&part.matrix, std::array::from_fn(|i| v[i] * cos + cross[i] * sin + axis[i] * along))
    };
    let mirror = geometry.mirror.map(f64::from);
    let offset = apply_f(&part.matrix, [0., 0.5 * mirror[1], 0.]);
    let origin = metres(part.position);
    Wing {
        position: std::array::from_fn(|i| origin[i] + offset[i]),
        normal: turn(fin.normal.map(f64::from)),
        heading: fin.wing.then(|| turn(std::array::from_fn(|i| -axis[i] * mirror[i]))),
        strength: (body_mass * 3e-5).min(0.2) * f64::from(fin.area) * 24.,
    }
}

/// Units in a prefab tank or bottle as it spawns, and how much of that is liquid.
fn contents(fluid: &Fluid, (kind, fill): (i32, f32)) -> (f64, f64) {
    let fill = f64::from(fill).clamp(0., 1.);
    match *fluid {
        Fluid::Bottle(space) => (FILL * space * fill.max(1. / ATMOSPHERES), 0.),
        Fluid::Tank(space) if is_gas(kind) => (FILL * space * fill.max(1. / ATMOSPHERES), 0.),
        Fluid::Tank(space) => (FILL * space * fill + space / ATMOSPHERES, FILL * space * fill),
        _ => (0., 0.),
    }
}

/// Pressure in atm. Small spaces treat everything as gas, large ones squeeze what the liquid leaves.
fn pressure(space: f64, units: f64, liquid: f64) -> f64 {
    if space <= 8. {
        return units / space * ATMOSPHERES;
    }
    let free = space - liquid;
    let gas = (units - liquid) * if free > 0. { (8. / free).min(1.) } else { 1. };
    (gas + (liquid * 4. / (space * ATMOSPHERES)).max(liquid - (space - 8.))) * ATMOSPHERES / 8.
}

/// Every run of pipes between fluid ports takes up to 40 l out of the prefab tanks on it, until the
/// pressure is the same. Returns the part of its contents that each tank gives away.
fn drained(input: &Input, parts: &[Part]) -> HashMap<usize, f64> {
    const RUN: f64 = 4.;
    // Openings by cell and side. A pipe joins its own, a port on a block stands alone.
    let mut openings: HashMap<(Point, usize), usize> = HashMap::new();
    let mut ports: Vec<Option<usize>> = Vec::new(); // the block of a port, None for a pipe
    for (index, part) in parts.iter().enumerate() {
        let geometry = &input.geometry[part.geometry];
        let own = ports.len();
        if geometry.pipe {
            ports.push(None);
        }
        for &(cell, side) in &geometry.openings {
            let Some(way) = usize::try_from(side).ok().filter(|side| *side < 6).map(direction) else { continue };
            let way = apply(&part.matrix, way);
            let Some(side) = (0..6).find(|&side| direction(side) == way) else { continue };
            let id = if geometry.pipe { own } else { ports.len() };
            if !geometry.pipe {
                ports.push(Some(index));
            }
            openings.insert((add(part.position, apply(&part.matrix, cell)), side), id);
        }
    }
    let mut joined: Vec<usize> = (0..ports.len()).collect();
    fn root(joined: &mut [usize], mut at: usize) -> usize {
        while joined[at] != at {
            joined[at] = joined[joined[at]];
            at = joined[at];
        }
        at
    }
    for (&(cell, side), &id) in &openings {
        if let Some(&other) = openings.get(&(add(cell, direction(side)), opposite(side))) {
            let (a, b) = (root(&mut joined, id), root(&mut joined, other));
            joined[a] = b;
        }
    }
    let mut runs: BTreeMap<usize, Vec<usize>> = BTreeMap::new();
    for (id, block) in ports.iter().enumerate() {
        if let Some(block) = block {
            runs.entry(root(&mut joined, id)).or_default().push(*block);
        }
    }
    let is_tank = |block: &usize| matches!(input.geometry[parts[*block].geometry].fluid, Fluid::Tank(_) | Fluid::Bottle(_));
    // Tanks that share a run settle at one pressure, together with all their runs.
    let mut groups: Vec<(Vec<usize>, f64)> = Vec::new();
    for blocks in runs.values().filter(|blocks| blocks.len() > 1) {
        let mut tanks: Vec<usize> = blocks.iter().copied().filter(is_tank).collect();
        if tanks.is_empty() {
            continue;
        }
        let mut count = 1.;
        groups.retain(|(other, runs)| {
            let apart = !other.iter().any(|tank| tanks.contains(tank));
            if !apart {
                tanks.extend(other);
                count += runs;
            }
            apart
        });
        tanks.sort_unstable();
        tanks.dedup();
        groups.push((tanks, count));
    }
    let mut out = HashMap::new();
    for (tanks, runs) in groups {
        let (mut space, mut units, mut liquid) = (0., 0., 0.);
        let mut large = 0.;
        for &tank in &tanks {
            let fluid = &input.geometry[parts[tank].geometry].fluid;
            let (Fluid::Tank(own) | Fluid::Bottle(own)) = *fluid else { continue };
            let (all, wet) = contents(fluid, parts[tank].contents);
            space += own;
            units += all;
            liquid += wet;
            large = f64::max(large, own);
        }
        if units <= 0. {
            continue;
        }
        // Several small tanks still act like gas, however much they hold together.
        let left = |part: f64| {
            let keep = 1. - part;
            if large <= 8. { units * keep / space * ATMOSPHERES } else { pressure(space, units * keep, liquid * keep) }
        };
        let (mut low, mut high) = (0., (runs * RUN / units).min(1.));
        for _ in 0..40 {
            let part = (low + high) / 2.;
            if left(part) > part * units / (runs * RUN) * ATMOSPHERES { low = part } else { high = part }
        }
        out.extend(tanks.into_iter().map(|tank| (tank, low)));
    }
    out
}

pub fn analyse(input: &Input) -> Flight {
    let mut flight = Flight { pipes: super::pipes::trace(input), assemblies: super::pipes::assemblies(input), ..Flight::default() };
    // The physics engine keeps joined bodies within a mass ratio of 40: it moves mass from the
    // heavy ones to the light ones, and corrects gravity so that each still weighs the same.
    let dry: f64 = input.bodies.iter().map(|(mass, _)| *mass).sum();
    let heaviest = input.bodies.iter().map(|(mass, _)| *mass).fold(0., f64::max);
    let raised: f64 = input.bodies.iter().map(|(mass, _)| mass.max(heaviest / 40.)).sum();
    for (body_index, (own, parts)) in input.bodies.iter().enumerate() {
        let mass = own.max(heaviest / 40.) * if raised > 0. { dry / raised } else { 1. };
        // Fluids are pulled down by the same corrected gravity.
        let gravity = if mass > 0. { own / mass } else { 1. };
        let skin = skin(input, parts);
        let outside = skin.outside();

        let mut hull =
            Hull { area: [0.; FACES], center: [[0.; 3]; FACES], faces: 0, wings: Vec::new() };
        for (&cell, &mask) in &outside {
            let at = metres(cell);
            for face in (0..FACES).filter(|face| mask & (1 << face) != 0) {
                hull.faces += 1;
                hull.area[face] += area(face);
                for axis in 0..3 {
                    hull.center[face][axis] += area(face) * (at[axis] + CENTERS[face][axis]);
                }
            }
        }
        for face in 0..FACES {
            if hull.area[face] > 0. {
                hull.center[face] = hull.center[face].map(|v| v / hull.area[face]);
            }
        }

        // Weight of a unit of fluid in a custom tank drops as the body gets heavier, and so does what
        // the water around it can carry.
        let heavy = ((mass - 2000.) / 23000.).clamp(0., 1.);
        let sea = VOXEL_VOLUME / (1. + heavy);
        body(&outside, |[x, y, z], part| {
            let part = part * sea;
            let runs = flight.layers.entry(y).or_default();
            match runs.last_mut() {
                Some((run, mass, of)) if *of == body_index && run[0] == x && run[2] + 1 == z => {
                    run[2] = z;
                    *mass += part;
                },
                _ => runs.push(([x, z, z], part, body_index)),
            }
        });

        let drained = drained(input, parts);
        let mut filled = Shell::new();
        let custom = gravity * 20. / (10. + 10. * heavy);
        for (index, part) in parts.iter().enumerate() {
            let geometry = &input.geometry[part.geometry];
            if let Some(fin) = &geometry.fin {
                hull.wings.push(wing(fin, geometry, part, mass));
            }
            let (kind, fill) = (part.contents.0, f64::from(part.contents.1).clamp(0., 1.));
            match geometry.fluid {
                Fluid::None => {},
                Fluid::Tank(space) | Fluid::Bottle(space) => {
                    let gas = is_gas(kind) || matches!(geometry.fluid, Fluid::Bottle(_));
                    let units = match geometry.fluid {
                        Fluid::Tank(_) if gas => FILL * space / ATMOSPHERES,
                        _ => {
                            let units = contents(&geometry.fluid, part.contents).0;
                            let moved = drained.get(&index).copied().unwrap_or(0.) * units;
                            flight.piped += moved * gravity;
                            units - moved
                        },
                    };
                    flight.tanks += 1;
                    // It pushes on the block's origin, not on the middle of the tank.
                    flight.fluids.push(Weight { body: body_index, mass: units * gravity, position: metres(part.position) });
                },
                Fluid::Spawner => {
                    let look = apply(&part.matrix, [0, geometry.mirror[1], 0]);
                    let Some(&face) = faces_of(&UNIT, 1, look).first() else { continue };
                    let bit = 1u64 << face;
                    let seen = |shell: &Shell| shell.get(&part.position).is_some_and(|m| m & bit != 0);
                    if seen(&filled) {
                        continue; // a second spawner in the same tank
                    }
                    if !skin.has(part.position, face) || seen(&outside) {
                        flight.open_tanks += 1;
                        continue;
                    }
                    let shell = skin.trace(part.position, face);
                    let (space, position) = volume(&shell);
                    for (cell, mask) in shell {
                        *filled.entry(cell).or_default() |= mask;
                    }
                    let units = FILL * space * fill;
                    let units = if is_gas(kind) { (units - space / ATMOSPHERES).max(0.) } else { units };
                    flight.tanks += 1;
                    flight.fluids.push(Weight { body: body_index, mass: units * custom, position });
                },
            }
        }
        flight.hulls.push(hull);
    }
    flight
}

/// Level flight: horizontal movement with the nose raised a little.
#[derive(Clone, Copy, PartialEq)]
pub struct Conditions {
    pub forward: [f64; 3],
    pub speed: f64,
    /// Degrees.
    pub pitch: f64,
}

#[derive(Clone, Copy)]
pub struct Lift {
    /// Newtons, upwards.
    pub force: f64,
    pub from_wings: f64,
    /// Metres, vehicle space.
    pub center: [f64; 3],
}

impl Hull {
    /// Air force on every face type and wing as (force, where), for a given velocity.
    /// `up` is the direction away from the ground.
    pub fn forces(&self, velocity: [f64; 3], up: [f64; 3]) -> (Vec<([f64; 3], [f64; 3])>, usize) {
        let speed = dot(velocity, velocity).sqrt();
        let fast = speed - AIR_THRESHOLD;
        let mut out = Vec::new();
        if fast <= 0. {
            return (out, 0);
        }
        let heading = velocity.map(|v| v / speed);
        let friction = {
            let extra = (speed - AIR_CAP).max(0.) * 8. + 1.;
            let coefficient = (20. / (fast * 55_248.62 + 10.) + 1.5) * 0.000_75;
            0.25 * 0.2 * 1.225 * coefficient * extra * fast * fast
        };
        for face in (0..FACES).filter(|&face| self.area[face] > 0.) {
            let raw = DIRECTIONS[face].map(f64::from);
            let length = dot(raw, raw).sqrt();
            let normal = raw.map(|v| v / length);
            let along = dot(heading, normal);
            let push = if along > 0. {
                along.powf(0.6) * (0.1 * fast * fast + 0.05 * fast)
            } else {
                along.abs().powf(0.4) * (0.05 * fast * fast + 0.025 * fast)
            };
            let lift = 0.25
                * (1. - along.abs())
                * dot(normal, up).clamp(0., 1.)
                * (fast * fast).min(AIR_CAP * AIR_CAP);
            let force = std::array::from_fn(|i| {
                self.area[face] * (normal[i] * (lift - push) - heading[i] * friction)
            });
            out.push((force, self.center[face]));
        }
        let hull = out.len();
        for wing in &self.wings {
            let mut push = dot(velocity, wing.normal);
            if let Some(nose) = wing.heading {
                let facing = dot(heading, nose);
                if facing > 0. {
                    push += facing.powi(5) * 3. * (fast / 25.).clamp(0., 1.);
                }
            }
            let push = push * fast * wing.strength;
            out.push((wing.normal.map(|v| -v * push), wing.position));
        }
        (out, hull)
    }
}

impl Flight {
    /// The direction most of the wing area is built to fly in.
    pub fn heading(&self) -> Option<[f64; 3]> {
        let mut sum = [0.; 3];
        for wing in self.hulls.iter().flat_map(|hull| &hull.wings) {
            if let Some(heading) = wing.heading {
                for axis in 0..3 {
                    sum[axis] += heading[axis] * wing.strength;
                }
            }
        }
        let axis = if sum[0].abs() > sum[2].abs() { 0 } else { 2 };
        (sum[axis].abs() > 1e-6).then(|| {
            let mut forward = [0.; 3];
            forward[axis] = sum[axis].signum();
            forward
        })
    }

    /// Height of the water when the vehicle floats level, in voxels. None if it would sink.
    pub fn waterline(&self, mass: f64) -> Option<f64> {
        let mut left = mass;
        for (&y, runs) in &self.layers {
            let carries: f64 = runs.iter().filter(|run| self.attached(run.2)).map(|(_, mass, _)| mass).sum();
            if carries >= left && carries > 0. {
                return Some(f64::from(y) - 0.5 + left / carries);
            }
            left -= carries;
        }
        None
    }

    /// Whether the main body and all that is joined to it floats. `center`: of its mass, in voxels.
    pub fn afloat(&self, mass: f64, center: [f64; 3]) -> Afloat {
        let mut cells = Vec::new();
        for (&y, runs) in &self.layers {
            for ([x, from, to], part, _) in runs.iter().filter(|run| self.attached(run.2)) {
                let each = part / f64::from(to - from + 1);
                cells.extend((*from..=*to).map(|z| ([f64::from(*x), f64::from(y), f64::from(z)], each)));
            }
        }
        let carries = cells.iter().map(|(_, part)| part).sum::<f64>() + 0.;
        let line = self.waterline(mass).filter(|_| mass > 0.);
        let (lean, trim) = match line {
            Some(_) => (rest(&cells, mass, center, 0), -rest(&cells, mass, center, 2)),
            None => (0., 0.),
        };
        let low = cells.iter().map(|(at, _)| at[1]).fold(f64::MAX, f64::min) - 0.5;
        Afloat { weighs: mass, carries, line, low, lean, trim }
    }

    /// Outline of the hull at a height, as lines between points (x, z), all in voxels.
    pub fn outline(&self, height: i32) -> Vec<[[f64; 2]; 2]> {
        let cells: HashSet<(i32, i32)> = self
            .layers
            .get(&height)
            .into_iter()
            .flatten()
            .filter(|run| self.attached(run.2))
            .flat_map(|([x, from, to], _, _)| (*from..=*to).map(|z| (*x, z)))
            .collect();
        // Sides that face the same way and touch become one line.
        let mut sides: BTreeMap<(bool, i32, i32), Vec<i32>> = BTreeMap::new();
        for &(x, z) in &cells {
            for way in [-1, 1] {
                if !cells.contains(&(x + way, z)) {
                    sides.entry((true, x, way)).or_default().push(z);
                }
                if !cells.contains(&(x, z + way)) {
                    sides.entry((false, z, way)).or_default().push(x);
                }
            }
        }
        let mut lines = Vec::new();
        for ((across, at, way), mut along) in sides {
            along.sort_unstable();
            let at = f64::from(at) + f64::from(way) * 0.5;
            for run in along.chunk_by(|a, b| a + 1 == *b) {
                let ends = [f64::from(run[0]) - 0.5, f64::from(run[run.len() - 1]) + 0.5];
                lines.push(ends.map(|end| if across { [at, end] } else { [end, at] }));
            }
        }
        lines
    }

    /// Whether a body belongs to the vehicle, and not to something next to it that nothing joins to it.
    pub fn attached(&self, body: usize) -> bool {
        self.assemblies.get(body).is_none_or(|&group| group == 0)
    }

    pub fn lift(&self, conditions: Conditions) -> Option<Lift> {
        let own = self.hulls.iter().enumerate().filter(|(body, _)| self.attached(*body));
        Self::lift_of(own.map(|(_, hull)| hull), conditions)
    }

    /// The lift on one body alone.
    pub fn lift_on(&self, body: usize, conditions: Conditions) -> Option<Lift> {
        Self::lift_of(self.hulls.get(body..=body)?, conditions)
    }

    fn lift_of<'a>(hulls: impl IntoIterator<Item = &'a Hull>, conditions: Conditions) -> Option<Lift> {
        let Conditions { forward, speed, pitch } = conditions;
        let (sin, cos) = pitch.to_radians().sin_cos();
        let velocity = std::array::from_fn(|i| speed * (cos * forward[i] - if i == 1 { sin } else { 0. }));
        let up: [f64; 3] = std::array::from_fn(|i| sin * forward[i] + if i == 1 { cos } else { 0. });
        let (mut force, mut from_wings, mut gross, mut moment) = (0., 0., 0., [0.; 3]);
        for hull in hulls {
            let (forces, wings) = hull.forces(velocity, up);
            for (index, (push, at)) in forces.into_iter().enumerate() {
                let raised = dot(push, up);
                force += raised;
                gross += raised.abs();
                if index >= wings {
                    from_wings += raised;
                }
                for axis in 0..3 {
                    moment[axis] += raised * at[axis];
                }
            }
        }
        // Near zero the "center" runs off to infinity and means nothing.
        (force.abs() > 1. && force.abs() > 0.1 * gross)
            .then(|| Lift { force, from_wings, center: moment.map(|v| v / force) })
    }
}
