//! Pipe runs and shafts of the vehicle: which blocks each one joins, what is in it or what turns it.
//! The same pipe block carries a fluid or a shaft, depending on what it meets.

use std::collections::{BTreeMap, HashMap, HashSet};

use super::flight::{Fluid, Input};
use super::transform_capture::Point;
use super::Matrix;

pub const TORQUE: i32 = 1;
pub const FLUID: i32 = 2;

/// Fluids by their number in the game, then coolant.
const FLUIDS: [&str; 14] = [
    "fresh water", "diesel", "jet fuel", "air", "exhaust", "oil", "sea water", "steam", "slurry", "saturated slurry",
    "oxygen", "nitrogen", "hydrogen", "coolant",
];
const COLORS: [[u8; 3]; 14] = [
    [80, 160, 240], [240, 184, 56], [255, 128, 64], [216, 236, 244], [150, 135, 122], [160, 80, 96], [40, 180, 200],
    [255, 255, 255], [160, 120, 80], [120, 90, 64], [122, 224, 255], [176, 224, 176], [255, 160, 224], [120, 200, 232],
];

/// A fluid or power node of a block.
#[derive(Clone, PartialEq)]
pub struct Port {
    pub kind: i32,
    pub label: String,
    pub about: String,
    pub cell: Point,
}

/// What a block definition has to do with pipes.
#[derive(Clone, PartialEq, Default)]
pub struct Plumbing {
    pub name: String,
    /// Engines, turbines and engine clutches drive a shaft, whatever their node says.
    pub engine: bool,
    /// The two power nodes of a piston engine and the like are no way through.
    pub closed: bool,
    /// Pumps only push along what is in the pipes: both sides are one system.
    pub pump: bool,
    pub ports: Vec<Port>,
    /// Cell, side and kind of every connection.
    pub openings: Vec<(Point, i32, i32)>,
    /// Where the other half of a pivot, hinge or slider sits.
    pub other: Option<Point>,
}

#[derive(Clone)]
pub struct End {
    pub cell: Point,
    /// The block, counted over all bodies like the components of the frame.
    pub part: usize,
    pub source: bool,
}

#[derive(Clone)]
pub struct Run {
    pub torque: bool,
    pub body: usize,
    /// Half a voxel each: from the middle of a cell to one of its sides, in voxels.
    pub lines: Vec<[[f64; 3]; 2]>,
    pub cells: HashSet<Point>,
    pub ends: Vec<End>,
    pub fluid: Option<usize>,
    /// The blocks that turn it, or the one that tells what is in it.
    pub from: Vec<String>,
    /// How certain the fluid is.
    sure: u8,
    next: Vec<usize>,
}

impl Run {
    pub fn color(&self) -> [u8; 3] {
        match (self.torque, self.fluid) {
            (true, _) if self.from.is_empty() => [176, 160, 154],
            (true, _) => [255, 150, 60],
            (_, Some(fluid)) => COLORS[fluid],
            _ => [220, 120, 180],
        }
    }

    pub fn text(&self) -> String {
        if self.torque {
            return match &self.from[..] {
                [] => "RPS: nothing drives it".to_owned(),
                [one] => format!("RPS from {one}"),
                [one, rest @ ..] => format!("RPS from {one} and {} more", rest.len()),
            };
        }
        match (self.fluid, self.from.first()) {
            (Some(fluid), Some(from)) => format!("{} ({from})", FLUIDS[fluid]),
            (None, Some(from)) => format!("unknown fluid from {from}"),
            _ => "unknown fluid".to_owned(),
        }
    }
}

fn turn(m: &Matrix, v: Point) -> Point {
    std::array::from_fn(|axis| v[0] * m[axis] + v[1] * m[3 + axis] + v[2] * m[6 + axis])
}

fn add(a: Point, b: Point) -> Point {
    std::array::from_fn(|i| a[i] + b[i])
}

fn way(side: i32) -> Point {
    let mut v = [0; 3];
    if let Some(axis) = v.get_mut((side / 2).unsigned_abs() as usize) {
        *axis = if side % 2 == 0 { 1 } else { -1 };
    }
    v
}

/// Whether two nodes of one block are two ends of the same way through it.
fn through(a: &str, b: &str) -> bool {
    fn cut(text: &str) -> (&str, bool) {
        let short = text.strip_suffix(" In").or(text.strip_suffix(" Out")).or(text.strip_prefix("In ")).or(text.strip_prefix("Out "));
        (short.unwrap_or(text), short.is_some())
    }
    let ((a, a_way), (b, b_way)) = (cut(a), cut(b));
    let pair = |text: &str| text.strip_suffix(" A").or(text.strip_suffix(" B")).map(str::to_owned);
    a == b || (!a_way && !b_way && pair(a).is_some() && pair(a) == pair(b))
}

/// Which fluid belongs to a node with this label, and how certain that is.
fn expected(label: &str, engine: bool, name: &str) -> Option<(usize, u8)> {
    Some(match label {
        "Air" => (3, 5),
        "Hydrogen" => (12, 5),
        "Oxygen" => (10, 5),
        "Fuel" => (if engine || name.starts_with("Modular") { 1 } else { 2 }, 4),
        _ if label.contains("Exhaust") => (4, 5),
        _ if label.contains("Coolant") => (13, 2),
        _ if label.contains("Steam") => (7, 4),
        _ if label.starts_with("Air ") => (3, 4),
        _ => return None,
    })
}

struct Joint {
    /// `None` for a pipe.
    port: Option<(usize, usize)>,
    kind: i32,
}

pub fn trace(input: &Input) -> Vec<Run> {
    let parts: Vec<_> = input.bodies.iter().enumerate().flat_map(|(body, (_, parts))| parts.iter().map(move |part| (body, part))).collect();
    let mut joints: Vec<Joint> = Vec::new();
    let mut openings: HashMap<(usize, Point, Point), usize> = HashMap::new();
    let mut own: HashMap<usize, Vec<usize>> = HashMap::new();
    for (index, (body, part)) in parts.iter().enumerate() {
        let geometry = &input.geometry[part.geometry];
        let plumbing = &geometry.plumbing;
        let mut pipe = None;
        for &(cell, side, kind) in &plumbing.openings {
            let id = if geometry.pipe {
                *pipe.get_or_insert_with(|| {
                    joints.push(Joint { port: None, kind: 0 });
                    joints.len() - 1
                })
            } else {
                let far = |port: &Port| (0..3).map(|i| (port.cell[i] - cell[i]).abs()).sum::<i32>();
                let Some(port) = (0..plumbing.ports.len()).filter(|&i| plumbing.ports[i].kind == kind).min_by_key(|&i| far(&plumbing.ports[i])) else { continue };
                let known = own.entry(index).or_default();
                match known.iter().find(|&&id| joints[id].port == Some((index, port))) {
                    Some(&id) => id,
                    None => {
                        joints.push(Joint { port: Some((index, port)), kind });
                        known.push(joints.len() - 1);
                        joints.len() - 1
                    },
                }
            };
            openings.insert((*body, add(part.position, turn(&part.matrix, cell)), turn(&part.matrix, way(side))), id);
        }
    }
    let mut up: Vec<usize> = (0..joints.len()).collect();
    fn root(up: &mut [usize], mut at: usize) -> usize {
        while up[at] != at {
            up[at] = up[up[at]];
            at = up[at];
        }
        at
    }
    for (&(body, cell, side), &id) in &openings {
        let Some(&other) = openings.get(&(body, add(cell, side), side.map(|v| -v))) else { continue };
        let (a, b) = (joints[id].kind, joints[other].kind);
        if a == 0 || b == 0 || a == b {
            let (a, b) = (root(&mut up, id), root(&mut up, other));
            up[a] = b;
        }
    }
    // The pipes on both sides of a pump are one run, drawn through it.
    let mut across: Vec<(usize, Point, Point)> = Vec::new();
    for (&index, ids) in &own {
        let (_, part) = parts[index];
        let plumbing = &input.geometry[part.geometry].plumbing;
        if !plumbing.pump {
            continue;
        }
        let port = |id: usize| joints[id].port.map(|(_, port)| &plumbing.ports[port]).filter(|port| port.kind == FLUID);
        for (i, &a) in ids.iter().enumerate() {
            for &b in &ids[i + 1..] {
                let (Some(from), Some(to)) = (port(a), port(b)) else { continue };
                if through(&from.label, &to.label) {
                    let (one, other) = (root(&mut up, a), root(&mut up, b));
                    up[one] = other;
                    let at = |port: &Port| add(part.position, turn(&part.matrix, port.cell));
                    across.push((a, at(from), at(to)));
                }
            }
        }
    }
    // Pipes that meet both a shaft and a fluid are two runs in one place.
    let mut kinds = vec![0; joints.len()];
    for (id, joint) in joints.iter().enumerate() {
        kinds[root(&mut up, id)] |= joint.kind;
    }
    let mut runs: BTreeMap<(usize, i32), Run> = BTreeMap::new();
    let mut sorted: Vec<_> = openings.iter().collect();
    sorted.sort_unstable();
    for (&(body, cell, side), &id) in sorted {
        let group = root(&mut up, id);
        for kind in [TORQUE, FLUID] {
            if kinds[group] & kind == 0 || (joints[id].kind != 0 && joints[id].kind != kind) {
                continue;
            }
            let run = runs.entry((group, kind)).or_insert_with(|| Run {
                torque: kind == TORQUE,
                body,
                lines: Vec::new(),
                cells: HashSet::new(),
                ends: Vec::new(),
                fluid: None,
                from: Vec::new(),
                sure: 0,
                next: Vec::new(),
            });
            let middle = cell.map(f64::from);
            run.lines.push([middle, std::array::from_fn(|i| middle[i] + f64::from(side[i]) / 2.)]);
            run.cells.insert(cell);
            let Some((index, port)) = joints[id].port else { continue };
            let (_, part) = parts[index];
            let geometry = &input.geometry[part.geometry];
            let plumbing = &geometry.plumbing;
            let port = &plumbing.ports[port];
            let source;
            if run.torque {
                source = plumbing.engine || port.about.contains("power output");
                if source {
                    run.from.push(plumbing.name.clone());
                }
            } else {
                let holds = !matches!(geometry.fluid, Fluid::None);
                let stored = holds.then_some((usize::try_from(part.contents.0).ok(), if part.contents.1 > 0. { 6 } else { 1 }));
                source = holds;
                let known = stored.and_then(|(fluid, sure)| Some((fluid.filter(|fluid| *fluid < 13)?, sure))).or_else(|| expected(&port.label, plumbing.engine, &plumbing.name));
                if let Some((fluid, sure)) = known.filter(|(_, sure)| *sure > run.sure) {
                    (run.fluid, run.sure, run.from) = (Some(fluid), sure, vec![plumbing.name.clone()]);
                } else if run.from.is_empty() && ["ocean", "exterior", "into the system"].iter().any(|word| port.about.contains(word)) {
                    run.from = vec![plumbing.name.clone()];
                }
            }
            run.ends.push(End { cell, part: index, source });
        }
    }
    for (id, from, to) in across {
        if let Some(run) = runs.get_mut(&(root(&mut up, id), FLUID)).filter(|_| from != to) {
            run.lines.push([from.map(f64::from), to.map(f64::from)]);
        }
    }
    // A shaft with several outputs of the same block counts them all; a long pipe draws in one piece already.
    let keys: Vec<_> = runs.keys().copied().collect();
    let place: HashMap<_, _> = keys.iter().enumerate().map(|(at, key)| (*key, at)).collect();
    let mut runs: Vec<Run> = runs.into_values().collect();
    let mut link = |a: usize, b: usize| {
        if a != b {
            runs[a].next.push(b);
            runs[b].next.push(a);
        }
    };
    let mut run_of = |id: usize| place.get(&(root(&mut up, id), joints[id].kind)).copied();
    let at: HashMap<Point, Vec<usize>> = own.keys().fold(HashMap::new(), |mut at, &index| {
        at.entry(parts[index].1.position).or_insert_with(Vec::new).push(index);
        at
    });
    for (&index, ids) in &own {
        let (body, part) = parts[index];
        let plumbing = &input.geometry[part.geometry].plumbing;
        for (i, &a) in ids.iter().enumerate() {
            for &b in &ids[i + 1..] {
                let label = |id: usize| joints[id].port.map_or("", |(_, port)| plumbing.ports[port].label.as_str());
                if joints[a].kind == joints[b].kind && !plumbing.closed && through(label(a), label(b)) {
                    if let (Some(a), Some(b)) = (run_of(a), run_of(b)) {
                        link(a, b);
                    }
                }
            }
        }
        let Some(other) = plumbing.other else { continue };
        for &other in at.get(&add(part.position, turn(&part.matrix, other))).into_iter().flatten() {
            if parts[other].0 == body {
                continue;
            }
            for &a in ids {
                for &b in &own[&other] {
                    if joints[a].kind == joints[b].kind {
                        if let (Some(a), Some(b)) = (run_of(a), run_of(b)) {
                            link(a, b);
                        }
                    }
                }
            }
        }
    }
    // What is certain goes through valves, pumps and gears first. An empty tank says little.
    for (torque, least) in [(false, 2), (false, 1), (true, 0)] {
        let known = |run: &Run| if torque { !run.from.is_empty() } else { run.sure >= least };
        let mut open: Vec<usize> = (0..runs.len()).filter(|&i| runs[i].torque == torque && known(&runs[i])).collect();
        let mut done = 0;
        while let Some(&from) = open.get(done) {
            done += 1;
            for to in runs[from].next.clone() {
                if known(&runs[to]) {
                    continue;
                }
                (runs[to].fluid, runs[to].sure, runs[to].from) = (runs[from].fluid, runs[from].sure, runs[from].from.clone());
                open.push(to);
            }
        }
    }
    runs
}

/// For every body the lowest one it hangs together with, over pivots, hinges, sliders, ammo belts and the like.
/// Bodies that nothing joins become vehicles of their own when they spawn.
pub fn assemblies(input: &Input) -> Vec<usize> {
    let mut at: HashMap<Point, Vec<usize>> = HashMap::new();
    for (body, (_, parts)) in input.bodies.iter().enumerate() {
        for part in parts {
            at.entry(part.position).or_default().push(body);
        }
    }
    let mut group: Vec<usize> = (0..input.bodies.len()).collect();
    let mut join = |a: usize, b: usize| {
        let (low, high) = (group[a].min(group[b]), group[a].max(group[b]));
        group.iter_mut().filter(|g| **g == high).for_each(|g| *g = low);
    };
    for (body, (_, parts)) in input.bodies.iter().enumerate() {
        for part in parts {
            let Some(other) = input.geometry[part.geometry].plumbing.other else { continue };
            for &far in at.get(&add(part.position, turn(&part.matrix, other))).into_iter().flatten() {
                join(body, far);
            }
        }
    }
    for &(a, b) in input.belts.iter().filter(|(a, b)| a.max(b) < &input.bodies.len()) {
        join(a, b);
    }
    group
}

#[cfg(test)]
mod tests {
    use super::super::flight::{Geometry, Part};
    use super::*;

    const LEVEL: Matrix = [1, 0, 0, 0, 1, 0, 0, 0, 1];

    fn part(geometry: usize, position: Point) -> Part {
        Part { geometry, position, matrix: LEVEL, contents: (0, 0.) }
    }

    #[test]
    fn unattached_bodies_stand_alone() {
        let hinge = Geometry { plumbing: Plumbing { other: Some([0, 1, 0]), ..Plumbing::default() }, ..Geometry::default() };
        let input = Input {
            geometry: vec![Geometry::default(), hinge],
            bodies: vec![
                (10., vec![part(0, [0, 0, 0]), part(1, [1, 0, 0])]),
                (5., vec![part(0, [-30, 0, 0])]),
                (2., vec![part(0, [1, 1, 0]), part(1, [1, 5, 0])]),
                (1., vec![part(0, [1, 6, 0])]),
                (3., vec![part(0, [40, 0, 0])]),
            ],
            belts: vec![(4, 2)],
        };
        assert_eq!(assemblies(&input), [0, 1, 0, 0, 0]);
    }

    #[test]
    fn a_pump_does_not_split_the_pipes() {
        let port = |label: &str, cell| Port { kind: FLUID, label: label.to_owned(), about: String::new(), cell };
        let pipe = Geometry {
            pipe: true,
            plumbing: Plumbing { openings: vec![([0; 3], 4, 0), ([0; 3], 5, 0)], ..Plumbing::default() },
            ..Geometry::default()
        };
        let block = |pump| Geometry {
            plumbing: Plumbing {
                pump,
                ports: vec![port("Fluid In", [0, 0, 0]), port("Fluid Out", [0, 0, 1])],
                openings: vec![([0, 0, 0], 5, FLUID), ([0, 0, 1], 4, FLUID)],
                ..Plumbing::default()
            },
            ..Geometry::default()
        };
        let runs = |pump| {
            let parts = vec![part(0, [0, 0, -1]), part(1, [0, 0, 0]), part(0, [0, 0, 2])];
            trace(&Input { geometry: vec![pipe.clone(), block(pump)], bodies: vec![(1., parts)], belts: Vec::new() })
        };
        let (valve, pump) = (runs(false), runs(true));
        assert_eq!((valve.len(), pump.len()), (2, 1));
        assert_eq!((pump[0].ends.len(), pump[0].cells.len()), (2, 4));
        assert!(pump[0].lines.contains(&[[0., 0., 0.], [0., 0., 1.]]));
    }

    #[test]
    fn labels() {
        assert!(through("Fluid In", "Fluid Out") && through("RPS A", "RPS B") && through("In Coolant", "Out Coolant"));
        assert!(!through("Fluid A In", "Fluid B Out") && !through("Air", "Exhaust") && !through("Fuel", "Air"));
        assert_eq!((0..6).map(way).collect::<Vec<_>>(), [[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1]]);
    }
}
