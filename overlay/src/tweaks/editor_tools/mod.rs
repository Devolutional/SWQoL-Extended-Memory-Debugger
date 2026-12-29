//! Editor Tools: an overlay for the vehicle editor with a component browser, an inspector that can
//! edit installed components, paint replacement, undo, and markers for wires, dry and wet mass,
//! lift, radars and joints. Radars are also drawn on spawned vehicles.
//!
//! Threads: the HUD queues `Command`s and reads copies. The editor's own tick, hooked by
//! `transform_capture`, executes them and is the only place that touches the vehicle.

use std::{
    collections::{BTreeSet, HashSet},
    cell::RefCell,
    collections::VecDeque,
    sync::{
        atomic::{AtomicBool, AtomicU32, Ordering},
        Arc, Mutex, MutexGuard, PoisonError,
    },
    time::{Duration, Instant},
};

use hudhook::imgui::{
    ColorEditFlags, Drag, DrawListMut, ImColor32, ListClipper, SelectableFlags,
    TableColumnFlags, TableColumnSetup, TableFlags, TreeNodeFlags, Ui,
};

use self::fields::{Field, Kind};
use self::flight::{Afloat, Conditions, Flight, Lift};
use self::game::{
    plural, Beam, Command, Detail, Frame, Joint, Link, Mat4, Radar, Rgb, Sweep, Undo, Value, View,
    VOXEL,
};
use super::transform_edit::{transform_capture, Matrix};
use super::{Defaults, Tweak, TweakConfig};
use crate::menu::{scaled, Page};

mod faces;
mod fields;
mod flight;
mod game;
mod pipes;
pub(in crate::tweaks) mod world;
mod weapons;
mod xml;

const UNDO_LIMIT: usize = 64;
/// The editor stopped ticking (left the editor, or a menu that pauses it is open).
const STALE: Duration = Duration::from_millis(700);
const DETAIL_INTERVAL: Duration = Duration::from_millis(100);

const ON: Defaults<bool> = Defaults::new(true, false);
const OFF: Defaults<bool> = Defaults::new(false, false);

static SHOW_STATS: AtomicBool = AtomicBool::new(false);
static SHOW_AFLOAT: AtomicBool = AtomicBool::new(true);
static SHOW_SELECTION: AtomicBool = AtomicBool::new(false);
static SHOW_WIRES: AtomicBool = AtomicBool::new(false);
static SHOW_ALL_WIRES: AtomicBool = AtomicBool::new(false);
static SHOW_MASS: AtomicBool = AtomicBool::new(false);
static SHOW_LIFT: AtomicBool = AtomicBool::new(false);
static SHOW_BODIES: AtomicBool = AtomicBool::new(false);
static SHOW_RADARS: AtomicBool = AtomicBool::new(false);
static SHOW_OCEAN: AtomicBool = AtomicBool::new(false);
static SHOW_WORLD_RADARS: AtomicBool = AtomicBool::new(false);
/// Radars that are off are left out in the world.
static ONLY_ACTIVE: AtomicBool = AtomicBool::new(false);
static SHOW_WORLD_SWEEPS: AtomicBool = AtomicBool::new(false);
static SHOW_WORLD_TARGETS: AtomicBool = AtomicBool::new(false);
static SHOW_WORLD_SHOTS: AtomicBool = AtomicBool::new(false);
/// Metres.
static WORLD_DISTANCE: AtomicU32 = AtomicU32::new(5000);
static SHOW_JOINTS: AtomicBool = AtomicBool::new(false);
static SHOW_FLUIDS: AtomicBool = AtomicBool::new(false);
static SHOW_SHAFTS: AtomicBool = AtomicBool::new(false);

/// Text of the drawings, each kind with its own switch.
#[derive(Clone, Copy)]
enum Words {
    All,
    Radar,
    Sweep,
    TargetName,
    TargetState,
    TargetData,
    WeaponName,
    Impact,
    EditorRadar,
    EditorOcean,
    EditorJoints,
    EditorWires,
    EditorMarks,
    EditorPipes,
}

static WORDS: [AtomicBool; 14] = [const { AtomicBool::new(false) }; 14];

fn says(words: Words) -> bool {
    [Words::All, words].iter().all(|&words| WORDS[words as usize].load(Ordering::Relaxed))
}

/// The flight model is being worked out on its own thread.
static ANALYSING: AtomicBool = AtomicBool::new(false);

// ---- state shared by the editor thread and the HUD -----------------------------------------

struct Status {
    text: String,
    error: bool,
    since: Instant,
}

struct State {
    vehicle: usize,
    commands: Vec<Command>,
    undo: VecDeque<Undo>,
    frame: Option<Arc<Frame>>,
    detail: Option<Arc<Detail>>,
    /// The flight model and the frame it was made from.
    flight: Option<(Arc<Frame>, Arc<Flight>)>,
    view: Option<View>,
    status: Option<Status>,
    ticked: Option<Instant>,
    /// Something else is on the screen than the vehicle, see [`game::covered`].
    covered: bool,
    next_frame: Option<Instant>,
    next_detail: Option<Instant>,
    /// Component and time of the last edit as text.
    typed: Option<(usize, Instant)>,
}

static STATE: Mutex<State> = Mutex::new(State {
    vehicle: 0,
    commands: Vec::new(),
    undo: VecDeque::new(),
    frame: None,
    detail: None,
    flight: None,
    view: None,
    status: None,
    ticked: None,
    covered: false,
    next_frame: None,
    next_detail: None,
    typed: None,
});

fn state() -> MutexGuard<'static, State> {
    STATE.lock().unwrap_or_else(PoisonError::into_inner)
}

impl State {
    fn remember(&mut self, undo: Undo) {
        if self.undo.len() == UNDO_LIMIT {
            self.undo.pop_front();
        }
        self.undo.push_back(undo);
    }

    fn refresh(&mut self) {
        self.next_frame = None;
        self.next_detail = None;
    }
}

fn send(command: Command) {
    state().commands.push(command);
}

/// The matrix editor changed a component. Consecutive steps undo one at a time.
pub(super) unsafe fn record_move(component: usize, position: transform_capture::Point, matrix: Matrix) {
    let undo = Undo::place(component, position, matrix);
    let mut state = state();
    state.remember(undo);
    state.refresh();
}

pub(super) unsafe fn on_editor_tick(editor: usize, native: &transform_capture::Native) {
    let vehicle = transform_capture::read::<usize>(editor, native.layout.vehicle);
    let covered = game::covered(editor, native);
    let now = Instant::now();
    let commands = {
        let mut state = state();
        state.ticked = Some(now);
        state.covered = covered;
        if state.vehicle != vehicle {
            // Another vehicle was loaded: addresses from the old one mean nothing now.
            state.vehicle = vehicle;
            state.commands.clear();
            state.undo.clear();
            state.frame = None;
            state.detail = None;
            state.flight = None;
            state.refresh();
        }
        std::mem::take(&mut state.commands)
    };
    if vehicle == 0 {
        return;
    }

    // STATE stays unlocked while game code runs, because the hooks can lock it too.
    for command in commands {
        let result = if matches!(command, Command::Undo) {
            let undo = {
                let mut state = state();
                state.typed = None;
                state.undo.pop_back()
            };
            match undo {
                Some(undo) => game::restore(editor, undo, native),
                None => Err("Nothing to undo"),
            }
        } else {
            let typed = if let Command::Xml(component, _) = &command { Some(*component) } else { None };
            game::execute(editor, command, native).map(|outcome| {
                let mut state = state();
                // Typing a number takes several edits, but is undone in one step.
                let more = state.typed.is_some_and(|(component, last)| {
                    Some(component) == typed && last.elapsed() < Duration::from_secs(2)
                });
                state.typed = typed.map(|component| (component, now));
                if let Some(undo) = outcome.undo.filter(|_| !more) {
                    state.remember(undo);
                }
                drop(state);
                outcome.message
            })
        };
        let mut state = state();
        state.refresh();
        state.status = match result {
            Ok(text) if text.is_empty() => None,
            Ok(text) => Some(Status { text, error: false, since: now }),
            Err(text) => Some(Status { text: text.to_owned(), error: true, since: now }),
        };
    }

    let (frame, detail) = {
        let state = state();
        (
            state.next_frame.map_or(true, |due| now >= due),
            state.next_detail.map_or(true, |due| now >= due),
        )
    };
    if frame {
        let started = Instant::now();
        let frame = Arc::new(game::frame(vehicle, native));
        // At most ~2% of the editor's time, however large the vehicle is.
        let pause = (started.elapsed() * 50).max(Duration::from_millis(400));
        let stale = {
            let mut state = state();
            state.frame = Some(frame.clone());
            state.next_frame = Some(now + pause);
            state.flight.as_ref().map_or(true, |(from, _)| from.flight != frame.flight)
        };
        if stale && !ANALYSING.swap(true, Ordering::AcqRel) {
            analyse(vehicle, frame);
        }
    }

    let selected = transform_capture::snapshot().filter(|s| s.vehicle == vehicle);
    if let Some(selection) = selected {
        let changed = state().detail.as_ref().map(|d| d.component) != Some(selection.component);
        if changed || detail {
            let frame = state().frame.clone();
            let detail = frame
                .map(|frame| Arc::new(game::detail(vehicle, selection.component, &frame, native)));
            let mut state = state();
            state.detail = detail;
            state.next_detail = Some(now + DETAIL_INTERVAL);
        }
    } else {
        state().detail = None;
    }

    let view = game::view(editor, vehicle);
    state().view = view;
}

/// Large vehicles take a moment, so this does not hold up the editor.
fn analyse(vehicle: usize, frame: Arc<Frame>) {
    struct Done;
    impl Drop for Done {
        fn drop(&mut self) {
            ANALYSING.store(false, Ordering::Release);
        }
    }
    let done = Done;
    std::thread::spawn(move || {
        let _done = done;
        let mut flight = flight::analyse(&frame.flight);
        let balance = Balance::new(&frame, &flight);
        flight.afloat = Some(flight.afloat(balance.dry + balance.fluids, balance.wet_center));
        let flight = Arc::new(flight);
        let mut state = state();
        if state.vehicle == vehicle {
            state.flight = Some((frame, flight));
        }
    });
}

/// Dry and wet mass with their centers, in voxels.
struct Balance {
    dry: f64,
    dry_center: [f64; 3],
    fluids: f64,
    wet_center: [f64; 3],
}

impl Balance {
    /// The main body and all that is joined to it. What stands apart becomes a vehicle of its own.
    fn new(frame: &Frame, flight: &Flight) -> Self {
        Self::of(frame, flight, |body| flight.attached(body))
    }

    fn of(frame: &Frame, flight: &Flight, counts: impl Fn(usize) -> bool) -> Self {
        let own = |body: &(usize, &(f64, [f64; 3]))| counts(body.0);
        let dry = frame.masses.iter().enumerate().filter(own).map(|(_, (mass, _))| mass).sum::<f64>();
        let within = || flight.fluids.iter().filter(|fluid| counts(fluid.body));
        let fluids = within().map(|fluid| fluid.mass).sum::<f64>() + 0.;
        let wet = dry + fluids;
        let blocks: [f64; 3] = std::array::from_fn(|axis| {
            frame.masses.iter().enumerate().filter(own).map(|(_, (mass, center))| mass * center[axis]).sum()
        });
        let wet_center = std::array::from_fn(|axis| {
            let moment = within().map(|fluid| fluid.mass * fluid.position[axis] / VOXEL).sum::<f64>();
            if wet > 0. { (blocks[axis] + moment) / wet } else { 0. }
        });
        Self { dry, dry_center: blocks.map(|v| if dry > 0. { v / dry } else { 0. }), fluids, wet_center }
    }
}

/// The same for one body: the main one, or what a pivot, hinge, track or rope hub carries.
struct BodyBalance {
    index: usize,
    balance: Balance,
    lift: Option<Lift>,
    /// Joined to nothing.
    apart: bool,
}

impl BodyBalance {
    fn all(frame: &Frame, flight: &Flight, conditions: Conditions) -> Vec<Self> {
        let body = |(index, &(dry, dry_center)): (usize, &(f64, [f64; 3]))| {
            let own = || flight.fluids.iter().filter(move |fluid| fluid.body == index);
            let fluids = own().map(|fluid| fluid.mass).sum::<f64>();
            let wet = dry + fluids;
            let wet_center = std::array::from_fn(|axis| {
                let moment = own().map(|fluid| fluid.mass * fluid.position[axis] / VOXEL).sum::<f64>();
                if wet > 0. { (dry * dry_center[axis] + moment) / wet } else { 0. }
            });
            let balance = Balance { dry, dry_center, fluids, wet_center };
            Self { index, balance, lift: flight.lift_on(index, conditions), apart: !flight.attached(index) }
        };
        frame.masses.iter().enumerate().map(body).collect()
    }

    fn name(&self) -> String {
        if self.index == 0 { "Main".to_owned() } else { format!("Sub {}", self.index) }
    }
}

/// Where the water is drawn.
struct Sea {
    /// Where the vehicle floats; otherwise `clearance` metres below its lowest block.
    floats: bool,
    clearance: f32,
    /// Hull outline at the water, and what it was made for.
    outline: Option<(usize, i32, Vec<[[f64; 2]; 2]>)>,
}

/// The water surface in voxels of the main body.
struct Water<'a> {
    height: f64,
    min: [f64; 3],
    max: [f64; 3],
    outline: &'a [[[f64; 2]; 2]],
}

/// How one radar looks at the water. Angles in degrees, distances in metres.
struct Outlook {
    /// Straight below the radar, on the water.
    foot: [f64; 3],
    from: [f64; 3],
    /// Level direction the radar looks in.
    heading: [f64; 3],
    height: f64,
    pitch: f64,
    /// Lowest and highest edge of the beam.
    edges: [f64; 2],
}

impl Outlook {
    /// Where a line at this angle meets the water.
    fn meets(&self, angle: f64) -> Option<f64> {
        (self.height > 0. && angle < -0.01).then(|| self.height / -angle.to_radians().tan())
    }

    fn text(&self) -> String {
        let [low, high] = self.edges;
        let aim = if self.pitch.abs() < 0.05 {
            "level with the ocean line".to_owned()
        } else {
            let way = if self.pitch > 0. { "above" } else { "below" };
            format!("aims {:.1}° {way} the ocean line", self.pitch.abs())
        };
        format!("{aim}, beam {low:+.1}° to {high:+.1}°")
    }

    fn water_text(&self) -> String {
        let [low, high] = self.edges;
        if self.height <= 0. {
            return format!("{:.2} m under water", -self.height);
        }
        let height = format!("{:.2} m above the water", self.height);
        if low >= 0. {
            return format!("{height}, the beam passes over it");
        }
        let near = self.meets(low).map(distance_text).unwrap_or_default();
        match self.meets(high) {
            Some(far) => format!("{height}, the beam hits it from {near} to {}", distance_text(far)),
            None => format!("{height}, the beam hits it from {near} on"),
        }
    }
}

/// Space the blocks of the main body take, in voxels.
fn extent(frame: &Frame) -> Option<([f64; 3], [f64; 3])> {
    let parts = &frame.flight.bodies.first()?.1;
    let first = parts.first()?.position;
    let (mut min, mut max) = (first, first);
    for part in parts {
        for axis in 0..3 {
            min[axis] = min[axis].min(part.position[axis]);
            max[axis] = max[axis].max(part.position[axis]);
        }
    }
    Some((min.map(|v| f64::from(v) - 0.5), max.map(|v| f64::from(v) + 0.5)))
}

impl Sea {
    fn water(&mut self, frame: &Frame, flight: Option<&Flight>, balance: Option<&Balance>) -> Option<Water<'_>> {
        let (min, max) = extent(frame)?;
        let height = if self.floats {
            flight?.waterline(balance.map(|b| b.dry + b.fluids)?)?
        } else {
            min[1] - f64::from(self.clearance) / VOXEL
        };
        #[allow(clippy::cast_possible_truncation)]
        let layer = (height + 0.5).floor() as i32;
        let key = flight.map_or(0, |flight| std::ptr::from_ref(flight) as usize);
        if self.outline.as_ref().map(|(of, at, _)| (*of, *at)) != Some((key, layer)) {
            let lines = flight.map(|flight| flight.outline(layer)).unwrap_or_default();
            self.outline = Some((key, layer, lines));
        }
        Some(Water { height, min, max, outline: self.outline.as_ref().map_or(&[], |(_, _, l)| l) })
    }
}

/// Flight conditions for the center of lift. `forward` picks from FORWARD, 0 is automatic.
#[derive(Clone, Copy)]
struct Attitude {
    forward: usize,
    speed: f32,
    pitch: f32,
}

const FORWARD: [(&str, [f64; 3]); 4] =
    [("+Z", [0., 0., 1.]), ("-Z", [0., 0., -1.]), ("+X", [1., 0., 0.]), ("-X", [-1., 0., 0.])];

impl Attitude {
    fn conditions(self, flight: &Flight) -> Conditions {
        Conditions {
            forward: match self.forward {
                0 => flight.heading().unwrap_or(FORWARD[0].1),
                picked => FORWARD[(picked - 1) % FORWARD.len()].1,
            },
            speed: f64::from(self.speed),
            pitch: f64::from(self.pitch),
        }
    }
}

// ---- drawing on top of the world -----------------------------------------------------------

/// Logic node types: display name and color, matching the editor's own.
const LINK_KINDS: [(&str, [u8; 3]); 9] = [
    ("On/Off", [242, 84, 84]),
    ("Number", [115, 217, 102]),
    ("Power", [250, 153, 64]),
    ("Fluid", [89, 166, 255]),
    ("Electric", [250, 217, 77]),
    ("Composite", [204, 128, 242]),
    ("Video", [242, 166, 217]),
    ("Audio", [89, 217, 204]),
    ("Rope", [191, 179, 153]),
];

fn link_kind(kind: u32) -> (&'static str, [u8; 3]) {
    LINK_KINDS.get(kind as usize).copied().unwrap_or(("Other", [200, 200, 200]))
}

/// Distance of a radar's text, in voxels.
const LABEL: f64 = 24.;

struct Painter<'a> {
    list: DrawListMut<'a>,
    display: [f32; 2],
    view: &'a View,
    /// Where labels already are, so that the next one goes below them.
    labels: &'a RefCell<Vec<[f32; 4]>>,
}

impl Painter<'_> {
    fn matrix(&self, body: usize) -> Mat4 {
        self.view.bodies.get(body).map_or(self.view.vehicle, |body| {
            game::multiply(&self.view.vehicle, body)
        })
    }

    fn world(matrix: &Mat4, voxel: [f64; 3]) -> [f64; 3] {
        let p = voxel.map(|v| v * VOXEL);
        std::array::from_fn(|i| {
            matrix[i] * p[0] + matrix[4 + i] * p[1] + matrix[8 + i] * p[2] + matrix[12 + i]
        })
    }

    #[allow(clippy::cast_possible_truncation)]
    fn pixel(&self, camera: [f64; 3]) -> Option<[f32; 2]> {
        let aspect = f64::from(self.display[0]) / f64::from(self.display[1]);
        let [x, y] = self.view.flatten(camera, aspect)?;
        Some([
            (x as f32 * 0.5 + 0.5) * self.display[0],
            (0.5 - y as f32 * 0.5) * self.display[1],
        ])
    }

    /// Voxel coordinates to screen pixels.
    fn screen(&self, matrix: &Mat4, voxel: [f64; 3]) -> Option<[f32; 2]> {
        let at = self.pixel(self.view.from_camera(Self::world(matrix, voxel)))?;
        // Far outside the window, lines only cost time.
        let near = (0..2).all(|i| (at[i] / self.display[i] - 0.5).abs() < 4.);
        near.then_some(at)
    }

    fn line(&self, a: Option<[f32; 2]>, b: Option<[f32; 2]>, color: ImColor32, thickness: f32) {
        if let (Some(a), Some(b)) = (a, b) {
            self.list.add_line(a, b, color).thickness(thickness).build();
        }
    }

    fn aspect(&self) -> f64 {
        f64::from(self.display[0]) / f64::from(self.display[1])
    }

    /// The visible part of a line in voxel coordinates.
    fn segment(&self, matrix: &Mat4, a: [f64; 3], b: [f64; 3], color: ImColor32, thickness: f32) {
        let [a, b] = [a, b].map(|p| self.view.from_camera(Self::world(matrix, p)));
        if let Some([a, b]) = self.view.clip_line(a, b, self.aspect()) {
            self.line(self.pixel(a), self.pixel(b), color, thickness);
        }
    }

    fn path(&self, matrix: &Mat4, points: &[[f64; 3]], color: ImColor32, thickness: f32) {
        let points: Vec<_> = points.iter().map(|p| self.view.from_camera(Self::world(matrix, *p))).collect();
        // One connected line takes half the vertices of separate ones. It only breaks where it leaves the window.
        let mut line: Vec<[f32; 2]> = Vec::with_capacity(points.len());
        let mut end = None;
        let flush = |line: &mut Vec<[f32; 2]>| {
            let line = std::mem::take(line);
            if line.len() > 1 {
                self.list.add_polyline(line, color).thickness(thickness).build();
            }
        };
        for pair in points.windows(2) {
            let Some([a, b]) = self.view.clip_line(pair[0], pair[1], self.aspect()) else { continue };
            if end != Some(a) {
                flush(&mut line);
                line.extend(self.pixel(a));
            }
            line.extend(self.pixel(b));
            end = Some(b);
        }
        flush(&mut line);
    }

    /// The visible part of a flat shape without dents.
    fn fill(&self, matrix: &Mat4, corners: &[[f64; 3]], color: ImColor32) {
        let corners: Vec<_> = corners.iter().map(|p| self.view.from_camera(Self::world(matrix, *p))).collect();
        let shape = self.view.clip_shape(&corners, self.aspect());
        let mut shape: Vec<_> = shape.into_iter().filter_map(|p| self.pixel(p)).collect();
        if shape.len() < 3 {
            return;
        }
        // ImGui smooths the edge on the outside only when the corners go clockwise.
        let area: f32 = (0..shape.len())
            .map(|i| (shape[i], shape[(i + 1) % shape.len()]))
            .map(|(a, b)| a[0] * b[1] - b[0] * a[1])
            .sum();
        if area < 0. {
            shape.reverse();
        }
        self.list.add_polyline(shape, color).filled(true).build();
    }

    /// An arrow from the center of lift, `size` voxels long.
    fn lift(&self, matrix: &Mat4, lift: &Lift, size: f64, text: &str, below: f32) {
        let color = ImColor32::from_rgb(120, 255, 120);
        let at = lift.center.map(|v| v / VOXEL);
        let up = size * lift.force.signum();
        let tip = [at[0], at[1] + up, at[2]];
        self.segment(matrix, at, tip, color, 3.);
        for side in [[0.1, 0.], [-0.1, 0.], [0., 0.1], [0., -0.1]] {
            let barb = [tip[0] + side[0] * size, tip[1] - up * 0.2, tip[2] + side[1] * size];
            self.segment(matrix, tip, barb, color, 3.);
        }
        self.mark(matrix, at, color, text, below);
    }

    /// The marks of one body, with its weight. The text is a line lower than that of the whole vehicle.
    fn body(&self, body: &BodyBalance, mass: bool, lifts: bool) {
        const BELOW: f32 = 9.;
        let matrix = &self.matrix(body.index);
        let (name, balance) = (body.name(), &body.balance);
        if mass && balance.dry > 0. {
            let color = ImColor32::from_rgb(255, 214, 120);
            if balance.fluids > 0.05 {
                let wet = ImColor32::from_rgb(110, 180, 255);
                self.segment(matrix, balance.dry_center, balance.wet_center, wet, 1.5);
                self.mark(matrix, balance.wet_center, wet, "", 0.);
                let text = format!("{name}: {:.1} dry, {:.1} wet", balance.dry, balance.dry + balance.fluids);
                self.mark(matrix, balance.dry_center, color, &text, BELOW);
            } else {
                self.mark(matrix, balance.dry_center, color, &format!("{name}: {:.1}", balance.dry), BELOW);
            }
        }
        if let Some(lift) = body.lift.as_ref().filter(|_| lifts) {
            self.lift(matrix, lift, 4., &format!("{name}: lift {:.0} N", lift.force), BELOW);
        }
    }

    fn mark(&self, matrix: &Mat4, at: [f64; 3], color: ImColor32, text: &str, below: f32) {
        if let Some(at) = self.screen(matrix, at) {
            self.list.add_circle(at, 6., ImColor32::from_rgba(0, 0, 0, 160)).thickness(4.).build();
            self.list.add_circle(at, 6., color).thickness(2.).build();
            if !says(Words::EditorMarks) {
                return;
            }
            self.text([at[0] + 10., at[1] - 7. + below], color, text);
        }
    }

    /// The beam: its four edges and the outline of its end. `length` in metres.
    fn radar(&self, radar: &Radar, length: f64, words: Words, note: &str) {
        let matrix = &self.matrix(radar.body);
        let length = length / VOXEL;
        let yaw = radar.beam.yaw;
        let color = ImColor32::from_rgba(90, 225, 255, 230);
        let corners = [(-1., 1.), (1., 1.), (1., -1.), (-1., -1.)]
            .map(|(across, along)| radar.point(yaw, across, along, length));
        for i in 0..4 {
            self.segment(matrix, radar.position, corners[i], color, 1.5);
            self.segment(matrix, corners[i], corners[(i + 1) % 4], color, 1.5);
        }
        // The far end is often out of view, so the text stays close to the radar.
        if !says(words) {
            return;
        }
        if let Some(at) = self.screen(matrix, radar.point(yaw, 0., 0., length.min(LABEL))) {
            self.label(at, color, &format!("{}{note}", beam_text(&radar.beam)));
        }
    }

    /// A radar seen from the main body, where the water is level.
    fn outlook(&self, radar: &Radar, water: f64) -> Option<Outlook> {
        let (own, main) = (&self.matrix(radar.body), &self.matrix(0));
        let place = |p: [f64; 3]| -> [f64; 3] {
            let p = Self::world(own, p);
            let d: [f64; 3] = std::array::from_fn(|i| p[i] - main[12 + i]);
            std::array::from_fn(|axis| (0..3).map(|i| d[i] * main[axis * 4 + i]).sum::<f64>() / VOXEL)
        };
        let from = place(radar.position);
        let look = |along: f64| -> [f64; 3] {
            let to = place(radar.point(radar.beam.yaw, 0., along, 1.));
            std::array::from_fn(|i| to[i] - from[i])
        };
        let ahead = look(0.);
        let level = ahead[0].hypot(ahead[2]);
        if level < 0.05 {
            return None; // straight up or down
        }
        let heading = [ahead[0] / level, 0., ahead[2] / level];
        let angle = |v: [f64; 3]| v[1].atan2(flight::dot(v, heading)).to_degrees();
        let (a, b) = (angle(look(-1.)), angle(look(1.)));
        Some(Outlook {
            foot: [from[0], water, from[2]],
            from,
            heading,
            height: (from[1] - water) * VOXEL,
            pitch: angle(ahead),
            edges: [a.min(b), a.max(b)],
        })
    }

    /// The water around the vehicle and where it cuts the hull.
    fn water(&self, water: &Water) {
        const LINES: i32 = 8;
        let matrix = &self.matrix(0);
        let blue = |alpha| ImColor32::from_rgba(70, 140, 255, alpha);
        let margin = (0..3).map(|i| water.max[i] - water.min[i]).fold(0., f64::max) * 0.25 + 12.;
        let (low, high) = ([0, 2].map(|i| water.min[i] - margin), [0, 2].map(|i| water.max[i] + margin));
        let at = |x: f64, z: f64| [x, water.height, z];
        let corners = [at(low[0], low[1]), at(high[0], low[1]), at(high[0], high[1]), at(low[0], high[1])];
        self.fill(matrix, &corners, blue(26));
        for i in 0..=LINES {
            let mix = |axis: usize| low[axis] + (high[axis] - low[axis]) * f64::from(i) / f64::from(LINES);
            let (alpha, width) = if i % LINES == 0 { (200, 2.) } else { (60, 1.) };
            self.segment(matrix, at(mix(0), low[1]), at(mix(0), high[1]), blue(alpha), width);
            self.segment(matrix, at(low[0], mix(1)), at(high[0], mix(1)), blue(alpha), width);
        }
        for [a, b] in water.outline.iter().take(4000) {
            self.segment(matrix, at(a[0], a[1]), at(b[0], b[1]), blue(255), 3.);
        }
    }

    /// The ocean line one radar looks at: the water below its beam and at the end of it.
    fn ocean(&self, radar: &Radar, view: &Outlook, length: f64) {
        let matrix = &self.matrix(0);
        let blue = |alpha| ImColor32::from_rgba(70, 140, 255, alpha);
        let far = length / VOXEL;
        let on = |from: [f64; 3], turn: f64, away: f64| -> [f64; 3] {
            let (sin, cos) = turn.to_radians().sin_cos();
            let [x, _, z] = view.heading;
            [from[0] + (x * cos + z * sin) * away, from[1], from[2] + (z * cos - x * sin) * away]
        };
        self.segment(matrix, view.from, view.foot, blue(230), 2.);
        self.segment(matrix, view.foot, on(view.foot, 0., far), blue(255), 2.5);
        // Level through the radar: the angle to this one is the pitch.
        self.segment(matrix, view.from, on(view.from, 0., far), ImColor32::from_rgba(255, 255, 255, 150), 1.5);

        // The horizon at the end of the beam.
        let half = match radar.beam.sweep {
            Sweep::Full => 180.,
            Sweep::Limited(limit) => (limit + radar.beam.fov[0] / 2. + 10.).min(180.),
            _ => (radar.beam.fov[0] / 2. + 10.).min(180.),
        };
        let steps = (half / 3.).ceil().clamp(4., 60.) as i32;
        let rim: Vec<_> = (-steps..=steps)
            .map(|i| on(view.foot, half * f64::from(i) / f64::from(steps), far))
            .collect();
        self.path(matrix, &rim, blue(255), 2.5);

        for (angle, name) in view.edges.into_iter().zip(["Beam meets the water", "Top of the beam meets the water"]) {
            let Some(away) = view.meets(angle).filter(|away| *away <= length) else { continue };
            let spot = on(view.foot, 0., away / VOXEL);
            let side = [-1., 1.].map(|k| on(spot, 90., k * (away / VOXEL * 0.05).clamp(1., 40.)));
            self.segment(matrix, side[0], side[1], ImColor32::from_rgb(255, 235, 120), 3.);
            if let Some(at) = self.screen(matrix, spot).filter(|_| says(Words::EditorOcean)) {
                let text = format!("{name}, {}", distance_text(away));
                self.text([at[0] + 6., at[1] + 4.], ImColor32::from_rgb(255, 235, 120), &text);
            }
        }
        // Below the beam's own text.
        let label = radar.point(radar.beam.yaw, 0., 0., far.min(LABEL));
        if let Some(at) = self.screen(&self.matrix(radar.body), label).filter(|_| says(Words::EditorOcean)) {
            self.text([at[0] + 6., at[1] + 9.], ImColor32::from_rgb(150, 195, 255), &format!("{}\n{}", view.text(), view.water_text()));
        }
    }

    /// The area a sweep covers, out to `length` metres.
    fn coverage(&self, radar: &Radar, length: f64, color: ImColor32) {
        let matrix = &self.matrix(radar.body);
        let length = length / VOXEL;
        match radar.beam.sweep {
            Sweep::Full => {
                for along in [-1., 1.] {
                    self.path(matrix, &radar.arc(0., 360., along, length), color, 1.5);
                }
            },
            Sweep::Limited(limit) => {
                for along in [-1., 1.] {
                    self.path(matrix, &radar.arc(-limit, limit, along, length), color, 1.5);
                }
                for side in [-1., 1.] {
                    let edge = [-1., 1.].map(|along| radar.point(side * limit, side, along, length));
                    self.path(matrix, &[edge[0], radar.position, edge[1], edge[0]], color, 1.5);
                }
            },
            Sweep::Fixed | Sweep::Aimed => {},
        }
    }

    /// One line where the radar points right now, and one for each end of a limited sweep.
    fn sweep(&self, radar: &Radar, length: f64) {
        let matrix = &self.matrix(radar.body);
        let length = length / VOXEL;
        let green = ImColor32::from_rgb(120, 255, 140);
        self.segment(matrix, radar.position, radar.point(radar.beam.yaw, 0., 0., length), green, 1.5);
        if let Sweep::Limited(limit) = radar.beam.sweep {
            for side in [-limit, limit] {
                let end = radar.point(side, 0., 0., length);
                self.segment(matrix, radar.position, end, ImColor32::from_rgba(120, 255, 140, 120), 1.);
            }
        }
        if !says(Words::Sweep) {
            return;
        }
        if let Some(at) = self.screen(matrix, radar.point(radar.beam.yaw, 0., 0., length.min(LABEL))) {
            self.text([at[0] + 6., at[1] + 7.], green, &sweep_text(&radar.beam));
        }
    }

    /// The visible part of a line between two places in the world.
    fn stretch(&self, a: [f64; 3], b: [f64; 3], color: ImColor32, thickness: f32) {
        let [a, b] = [a, b].map(|p| self.view.from_camera(p));
        if let Some([a, b]) = self.view.clip_line(a, b, self.aspect()) {
            self.line(self.pixel(a), self.pixel(b), color, thickness);
        }
    }

    fn spot(&self, world: [f64; 3]) -> Option<[f32; 2]> {
        let at = self.pixel(self.view.from_camera(world))?;
        (0..2).all(|i| (at[i] / self.display[i] - 0.5).abs() < 0.6).then_some(at)
    }

    /// A box around something a radar should pick up.
    fn target(&self, target: &world::Target, radars: &str) {
        let Some((matrix, low, high)) = world::World::bounds(target.vehicle) else { return };
        let color = if target.in_beam { ImColor32::from_rgb(110, 255, 110) } else { ImColor32::from_rgb(255, 200, 70) };
        let corner = |i: usize| {
            world::place(&matrix, std::array::from_fn(|axis| if i >> axis & 1 == 1 { high[axis] } else { low[axis] }))
        };
        for i in 0..8 {
            for axis in 0..3 {
                if i >> axis & 1 == 0 {
                    self.stretch(corner(i), corner(i | 1 << axis), color, 1.5);
                }
            }
        }
        let middle = world::place(&matrix, std::array::from_fn(|i| (low[i] + high[i]) / 2.));
        let Some(at) = self.spot(middle) else { return };
        // Far away the box is smaller than a pixel.
        self.list.add_rect([at[0] - 7., at[1] - 7.], [at[0] + 7., at[1] + 7.], color).build();
        let mut text = Vec::new();
        if says(Words::TargetName) {
            text.push(format!("{}, {}", target.name, distance_text(target.distance)));
        }
        if says(Words::TargetState) {
            let state = match (target.in_beam, target.found) {
                (_, true) => "found by the last scan",
                (true, false) => "in the beam",
                (false, false) => "within the sweep",
            };
            text.push(format!("strength {:.2}, {state}{radars}", target.strength));
        }
        if says(Words::TargetData) {
            text.extend(target.contacts.iter().map(contact_text));
        }
        self.label(at, color, &text.join("\n"));
    }

    /// Something on a radar's composite that is no vehicle: a person, an object, a missile's part.
    fn loose(&self, contact: &world::Contact) {
        let Some(at) = self.spot(contact.at) else { return };
        let color = ImColor32::from_rgb(110, 255, 110);
        self.list.add_rect([at[0] - 7., at[1] - 7.], [at[0] + 7., at[1] + 7.], color).build();
        if says(Words::TargetData) {
            self.label(at, color, &contact_text(contact));
        }
    }

    /// The way of a shell from the muzzle to the sea, or to where it vanishes.
    fn trajectory(&self, weapon: &weapons::Weapon) {
        let path = weapon.path();
        let color = if weapon.loaded { ImColor32::from_rgb(255, 120, 90) } else { ImColor32::from_rgb(190, 150, 140) };
        for pair in path.points.windows(2) {
            self.stretch(pair[0].0, pair[1].0, color, 1.5);
        }
        // A dot every second.
        let mut second = 1.;
        for &(at, time) in &path.points {
            if time + 1e-6 >= second && second <= 60. {
                second = time.floor() + 1.;
                if let Some(at) = self.spot(at) {
                    self.list.add_circle(at, 2., color).filled(true).build();
                }
            }
        }
        let flat = |at: [f64; 3]| (at[0] - weapon.muzzle[0]).hypot(at[2] - weapon.muzzle[2]);
        if let Some(at) = self.spot(weapon.muzzle).filter(|_| says(Words::WeaponName)) {
            self.label(at, color, &weapon.name);
        }
        let Some(&(end, time)) = path.points.last() else { return };
        if let Some(at) = self.spot(end) {
            self.list.add_line([at[0] - 5., at[1] - 5.], [at[0] + 5., at[1] + 5.], color).thickness(2.).build();
            self.list.add_line([at[0] - 5., at[1] + 5.], [at[0] + 5., at[1] - 5.], color).thickness(2.).build();
            if !says(Words::Impact) {
                return;
            }
            let text = format!(
                "{}: {} at {}\n{time:.1} s, {:.0} m/s, top {:.0} m, spread {}{:.1} m",
                weapon.name,
                match path.end {
                    weapons::End::Sea => "sea level",
                    weapons::End::Fuse => "fuse goes off",
                    weapons::End::Vanished => "vanishes",
                },
                distance_text(flat(end)),
                path.speed,
                path.top,
                '±',
                weapon.spread * flat(end)
            );
            self.label(at, color, &text);
        }
    }

    /// The plane a joint turns in: the area its sub-body sweeps, the limits and the zero position.
    fn joint(&self, joint: &Joint) {
        let radius = joint.reach;
        let matrix = &self.matrix(joint.body);
        let [a, z] = [joint.axis, joint.zero];
        let across = [a[1] * z[2] - a[2] * z[1], a[2] * z[0] - a[0] * z[2], a[0] * z[1] - a[1] * z[0]];
        let point = |degrees: f64, radius: f64| -> [f64; 3] {
            let (sin, cos) = degrees.to_radians().sin_cos();
            std::array::from_fn(|i| joint.pivot[i] + (z[i] * cos + across[i] * sin) * radius)
        };
        let color = ImColor32::from_rgba(255, 170, 60, 235);
        let faint = ImColor32::from_rgba(255, 170, 60, 100);
        let glass = ImColor32::from_rgba(255, 170, 60, 26);

        let reach = joint.limit.unwrap_or(180.);
        let steps = (reach / 5.).ceil().clamp(2., 36.) as i32;
        let rim: Vec<_> = (-steps..=steps)
            .map(|i| point(reach * f64::from(i) / f64::from(steps), radius))
            .collect();
        // More than half a turn has a dent at the pivot, so each side is a shape of its own.
        #[allow(clippy::cast_sign_loss)]
        let middle = steps as usize;
        for side in [&rim[..=middle], &rim[middle..]] {
            let mut fan = vec![joint.pivot];
            fan.extend(side);
            self.fill(matrix, &fan, glass);
        }
        self.path(matrix, &rim, color, 2.);
        // Spokes make the plane readable from the side.
        for i in (-steps..=steps).step_by(4) {
            let spoke = point(reach * f64::from(i) / f64::from(steps), radius);
            self.segment(matrix, joint.pivot, spoke, faint, 1.);
        }
        if joint.limit.is_some() {
            for side in [-reach, reach] {
                self.segment(matrix, joint.pivot, point(side, radius), color, 2.);
            }
        }
        self.segment(matrix, joint.pivot, point(0., radius + 0.5), ImColor32::WHITE, 2.);
        let ends = [-1.5, 1.5].map(|k| std::array::from_fn(|i| joint.pivot[i] + a[i] * k));
        self.segment(matrix, ends[0], ends[1], ImColor32::from_rgb(255, 80, 80), 3.);
        if let Some(at) = self.screen(matrix, point(0., radius + 0.6)).filter(|_| says(Words::EditorJoints)) {
            let range = joint.limit.map_or("free".to_owned(), |limit| format!("±{limit:.0}°"));
            let text = format!("{range}, {:.2} m", joint.reach * VOXEL);
            self.text([at[0] + 4., at[1] - 7.], color, &text);
        }
    }

    /// Runs of pipes. With a block of one selected: only that one, and the logic of the blocks on it.
    fn pipes(&self, frame: &Frame, detail: Option<&Detail>, runs: &[pipes::Run]) {
        let on = [&SHOW_FLUIDS, &SHOW_SHAFTS].map(|flag| flag.load(Ordering::Relaxed));
        let shown: Vec<_> = runs.iter().filter(|run| on[usize::from(run.torque)] && run.ends.len() + run.cells.len() > 2).collect();
        let part = |at: usize| frame.components.get(at);
        let chosen = |run: &pipes::Run| {
            detail.is_some_and(|detail| {
                run.ends.iter().any(|end| part(end.part).is_some_and(|c| c.address == detail.component))
                    || detail.cells.iter().any(|cell| detail.body == run.body && run.cells.contains(cell))
            })
        };
        let any = shown.iter().any(|run| chosen(run));
        for run in shown {
            let hot = !any || chosen(run);
            let [r, g, b] = run.color();
            let color = ImColor32::from_rgba(r, g, b, if hot { 255 } else { 60 });
            let matrix = &self.matrix(run.body);
            for (thickness, color) in [(5.5, ImColor32::from_rgba(0, 0, 0, if hot { 150 } else { 30 })), (3., color)] {
                for [a, b] in &run.lines {
                    self.segment(matrix, *a, *b, color, thickness);
                }
            }
            for end in &run.ends {
                let Some(at) = self.screen(matrix, end.cell.map(f64::from)) else { continue };
                self.list.add_circle(at, if end.source { 6. } else { 4. }, color).filled(true).build();
                if end.source {
                    self.list.add_circle(at, 8.5, ImColor32::from_rgba(255, 255, 255, if hot { 255 } else { 60 })).thickness(1.5).build();
                }
            }
            if !hot {
                continue;
            }
            if says(Words::EditorPipes) {
                // In the middle of the run, on one of its pipes.
                #[allow(clippy::cast_precision_loss)]
                let count = run.lines.len().max(1) as f64;
                let mean: [f64; 3] = std::array::from_fn(|i| run.lines.iter().map(|line| line[0][i]).sum::<f64>() / count);
                let far = |p: &[f64; 3]| (0..3).map(|i| (p[i] - mean[i]).powi(2)).sum::<f64>();
                let middle = run.lines.iter().map(|line| line[0]).min_by(|a, b| far(a).total_cmp(&far(b)));
                if let Some(at) = middle.and_then(|middle| self.screen(matrix, middle)) {
                    self.label(at, color, &run.text());
                }
            }
            if any {
                self.pipe_logic(frame, run, detail.filter(|_| SHOW_WIRES.load(Ordering::Relaxed)).map(|detail| detail.component));
            }
        }
    }

    /// The on/off, number and composite wires that go into the blocks of a run.
    /// Those of the `drawn` block are there already.
    fn pipe_logic(&self, frame: &Frame, run: &pipes::Run, drawn: Option<usize>) {
        let on: Vec<usize> = run.ends.iter().filter_map(|end| frame.components.get(end.part)).map(|c| c.address).collect();
        let mut named = HashSet::new();
        for link in frame.links.iter().filter(|link| matches!(link.kind, 0 | 1 | 5) && !link.owners.iter().any(|&owner| Some(owner) == drawn)) {
            let Some(far) = (0..2).find(|&end| on.contains(&link.owners[1 - end])) else { continue };
            let ends = self.wire(link, 230, 2.);
            let Some(at) = ends[far].filter(|_| says(Words::EditorPipes) && named.insert(link.owners[far])) else { continue };
            let Some(from) = frame.components.iter().find(|c| c.address == link.owners[far]) else { continue };
            let (_, [r, g, b]) = link_kind(link.kind);
            let name = from.label.as_deref().unwrap_or(&frame.definitions[from.definition].name);
            self.label(at, ImColor32::from_rgb(r, g, b), name);
        }
    }

    fn cuboid(&self, matrix: &Mat4, min: [f64; 3], max: [f64; 3], color: ImColor32) {
        let corner = |i: usize| {
            let at = std::array::from_fn(|axis| if i >> axis & 1 == 1 { max[axis] } else { min[axis] });
            self.screen(matrix, at)
        };
        let corners: [_; 8] = std::array::from_fn(corner);
        for (thickness, color) in [(4., ImColor32::from_rgba(0, 0, 0, 140)), (2., color)] {
            for i in 0..8 {
                for axis in 0..3 {
                    if i >> axis & 1 == 0 {
                        self.line(corners[i], corners[i | 1 << axis], color, thickness);
                    }
                }
            }
        }
    }

    fn cross(&self, matrix: &Mat4, center: [f64; 3]) {
        for (axis, color) in [
            ImColor32::from_rgb(255, 90, 90),
            ImColor32::from_rgb(90, 255, 90),
            ImColor32::from_rgb(90, 150, 255),
        ]
        .into_iter()
        .enumerate()
        {
            let (mut a, mut b) = (center, center);
            a[axis] -= 4.;
            b[axis] += 4.;
            self.segment(matrix, a, b, color, 2.5);
        }
    }

    /// Text next to a spot, moved down as far as it takes to stay readable.
    fn label(&self, spot: [f32; 2], color: ImColor32, text: &str) {
        if text.is_empty() {
            return;
        }
        let font = crate::menu::font();
        #[allow(clippy::cast_precision_loss)]
        let size = [
            text.lines().map(|line| line.chars().count()).max().unwrap_or(0) as f32 * font * 0.55,
            text.lines().count() as f32 * font,
        ];
        let mut at = [spot[0] + 11., spot[1] - font / 2.];
        let mut labels = self.labels.borrow_mut();
        for _ in 0..24 {
            let hit = labels.iter().find(|r| at[0] < r[2] && r[0] < at[0] + size[0] && at[1] < r[3] && r[1] < at[1] + size[1]);
            let Some(hit) = hit else { break };
            at[1] = hit[3] + 2.;
        }
        labels.push([at[0], at[1], at[0] + size[0], at[1] + size[1]]);
        if at[1] > spot[1] {
            self.list.add_line(spot, [at[0] - 2., at[1] + font / 2.], color).build();
        }
        self.text(at, color, text);
    }

    fn text(&self, at: [f32; 2], color: ImColor32, text: &str) {
        self.list.add_text([at[0] + 1., at[1] + 1.], ImColor32::from_rgba(0, 0, 0, 200), text);
        self.list.add_text(at, color, text);
    }

    fn wire(&self, link: &Link, alpha: u8, thickness: f32) -> [Option<[f32; 2]>; 2] {
        let (_, [r, g, b]) = link_kind(link.kind);
        let ends = link.ends.map(|(point, body)| self.screen(&self.matrix(body), point.map(f64::from)));
        self.line(ends[0], ends[1], ImColor32::from_rgba(r, g, b, alpha), thickness);
        ends
    }
}

fn beam_text(beam: &Beam) -> String {
    let [width, height] = beam.fov;
    let mut text = format!("{width:.1}° x {height:.1}°");
    if beam.widest {
        text.push_str(" at most");
    }
    if beam.pitch.abs() > 0.05 {
        text.push_str(&format!(", {} {:.1}°", if beam.pitch > 0. { "up" } else { "down" }, beam.pitch.abs()));
    }
    text.push_str(", ");
    text.push_str(&distance_text(beam.range));
    text
}

/// One slot of a radar's composite, as logic gets it.
fn contact_text(contact: &world::Contact) -> String {
    let [distance, azimuth, elevation, age] = contact.numbers;
    let on = if contact.radar.is_empty() { String::new() } else { format!(" on {}", contact.radar) };
    let gone = contact.seen.elapsed().as_secs_f32();
    let when = if gone > 0.25 { format!("lost {gone:.1} s ago") } else { format!("{age:.0} ticks old") };
    format!(
        "ID {}{on} (numbers {}-{}), {when}\n  {:.0} m, azimuth {azimuth:+.4} ({:+.1}°), elevation {elevation:+.4} ({:+.1}°)",
        contact.slot,
        contact.slot * 4 - 3,
        contact.slot * 4,
        distance,
        azimuth * 360.,
        elevation * 360.
    )
}

fn distance_text(metres: f64) -> String {
    if metres < 1000. { format!("{metres:.0} m") } else { format!("{:.2} km", metres / 1000.) }
}

/// What the gimbal is doing, for the line in the world.
fn sweep_text(beam: &Beam) -> String {
    // The angle runs on past a full turn while the radar spins.
    let yaw = (beam.yaw + 180.).rem_euclid(360.) - 180.;
    let mut text = format!("yaw {yaw:.1}°, pitch {:.1}°", beam.pitch + 0.);
    match beam.sweep {
        Sweep::Fixed => text.push_str(", fixed"),
        Sweep::Aimed => text.push_str(", aimed by logic"),
        Sweep::Full | Sweep::Limited(_) => {
            let way = if beam.turning < 0. { "left" } else { "right" };
            text.push_str(&format!(", {way} {:.0}°/s", beam.turning.abs()));
            if let Sweep::Limited(limit) = beam.sweep {
                text.push_str(&format!(" within ±{limit:.0}°"));
            }
        },
    }
    if let Some(ticks) = beam.interval {
        text.push_str(&format!("\nscans every {ticks} tick{}", if ticks == 1 { "" } else { "s" }));
    }
    text
}

fn draw_markers(
    ui: &Ui,
    view: &View,
    frame: &Frame,
    detail: Option<&Detail>,
    balance: Option<&Balance>,
    lift: Option<Lift>,
    radar_length: f32,
    water: Option<&Water>,
    flight: Option<&Flight>,
    bodies: &[BodyBalance],
) {
    let labels = RefCell::default();
    let painter =
        Painter { list: ui.get_background_draw_list(), display: ui.io().display_size, view, labels: &labels };

    if SHOW_ALL_WIRES.load(Ordering::Relaxed) {
        for link in frame.links.iter().take(6000) {
            painter.wire(link, 150, 1.5);
        }
    }

    if let Some(detail) = detail {
        if SHOW_WIRES.load(Ordering::Relaxed) {
            for (link, name) in &detail.links {
                let ends = painter.wire(link, 255, 2.5);
                let far = usize::from(detail.cells.contains(&link.ends[0].0));
                if let Some(at) = ends[far].filter(|_| says(Words::EditorWires)) {
                    let (_, [r, g, b]) = link_kind(link.kind);
                    painter.text([at[0] + 6., at[1] - 6.], ImColor32::from_rgb(r, g, b), name);
                }
            }
        }
        if SHOW_SELECTION.load(Ordering::Relaxed) && !detail.cells.is_empty() {
            let (mut min, mut max) = ([f64::MAX; 3], [f64::MIN; 3]);
            for cell in &detail.cells {
                for axis in 0..3 {
                    min[axis] = min[axis].min(f64::from(cell[axis]) - 0.5);
                    max[axis] = max[axis].max(f64::from(cell[axis]) + 0.5);
                }
            }
            let color = ImColor32::from_rgb(255, 190, 40);
            painter.cuboid(&painter.matrix(detail.body), min, max, color);
        }
    }

    if SHOW_RADARS.load(Ordering::Relaxed) {
        for radar in frame.radars.iter().take(64) {
            let length = radar.beam.range * f64::from(radar_length) / 100.;
            painter.radar(radar, length, Words::EditorRadar, "");
            painter.coverage(radar, length, ImColor32::from_rgba(90, 225, 255, 110));
        }
        if let Some(water) = water {
            painter.water(water);
            for radar in frame.radars.iter().take(64) {
                if let Some(outlook) = painter.outlook(radar, water.height) {
                    painter.ocean(radar, &outlook, radar.beam.range * f64::from(radar_length) / 100.);
                }
            }
        }
    }
    painter.pipes(frame, detail, flight.map_or(&[], |flight| &flight.pipes));
    if SHOW_JOINTS.load(Ordering::Relaxed) {
        for joint in frame.joints.iter().take(500) {
            painter.joint(joint);
        }
    }

    let (mass, lifts) = (SHOW_MASS.load(Ordering::Relaxed), SHOW_LIFT.load(Ordering::Relaxed));
    // A body that nothing is joined to has the same lift as the vehicle, one arrow is enough.
    let alone = flight.is_none_or(|flight| (1..frame.bodies).all(|body| !flight.attached(body)));
    for body in bodies.iter().take(100) {
        painter.body(body, true, lifts && !(alone && body.index == 0));
    }
    let matrix = &painter.matrix(0);
    if mass && frame.mass > 0. {
        let wet = balance.filter(|balance| balance.fluids > 0.05);
        let center = balance.map_or(frame.center_of_mass, |balance| balance.dry_center);
        painter.cross(matrix, center);
        let name = if wet.is_some() { "Dry mass" } else { "Center of mass" };
        painter.mark(matrix, center, ImColor32::WHITE, name, 0.);
        if let Some(wet) = wet {
            let color = ImColor32::from_rgb(110, 180, 255);
            painter.segment(matrix, center, wet.wet_center, color, 1.5);
            painter.mark(matrix, wet.wet_center, color, "Wet mass", 0.);
        }
    }
    if let Some(lift) = lift.filter(|_| lifts) {
        painter.lift(matrix, &lift, 8., "Lift", 0.);
    }
}

// ---- tweak ---------------------------------------------------------------------------------

#[derive(Clone, Copy, PartialEq)]
enum Sort {
    Name,
    Mass,
}

pub struct EditorToolsTweak {
    enabled: Arc<AtomicBool>,
    error: Arc<Mutex<Option<String>>>,
    search: String,
    sort: Sort,
    /// Inspector inputs belong to this component.
    editing: usize,
    label: String,
    inputs: Vec<(String, bool)>,
    step: i32,
    all: bool,
    from: Rgb,
    to: Rgb,
    attitude: Attitude,
    xml: XmlEditor,
    /// Drawn length of radar beams, percent of their range.
    radar_length: f32,
    sea: Sea,
    world: world::World,
    /// Bodies with their own marks, and the vehicle they belong to.
    bodies: BTreeSet<usize>,
    bodies_of: usize,
}

/// The selected block as the text of its vehicle file.
#[derive(Default)]
struct XmlEditor {
    component: usize,
    text: String,
    /// Typed by the player and not in the vehicle yet.
    edited: bool,
    active: bool,
    live: bool,
    error: Option<String>,
}

impl XmlEditor {
    fn show(&mut self, ui: &Ui, detail: &Detail) {
        let Some(current) = &detail.xml else {
            ui.text_wrapped("A microcontroller holds its whole program here. Use the game's own editor for that.");
            return;
        };
        if self.component != detail.component || !self.active && !self.edited {
            self.component = detail.component;
            self.text = current.print();
            self.edited = false;
            self.error = None;
        }

        #[allow(clippy::cast_precision_loss)]
        let lines = (self.text.lines().count() + 1).clamp(4, 22) as f32;
        let size = [-1., lines * ui.text_line_height() + 8.];
        let changed = ui.input_text_multiline("##xml", &mut self.text, size).build();
        self.active = ui.is_item_active();
        if changed {
            self.edited = true;
        }
        let parsed = if self.edited { Some(xml::Element::parse(&self.text)) } else { None };
        self.error = parsed.as_ref().and_then(|parsed| parsed.as_ref().err().cloned());

        ui.checkbox("Live", &mut self.live);
        if ui.is_item_hovered() {
            ui.tooltip_text("Changes go into the vehicle while you type.");
        }
        ui.same_line();
        let ready = matches!(parsed, Some(Ok(_)));
        let mut apply = self.live && changed && ready;
        ui.disabled(!ready || self.live, || apply |= ui.button("Apply"));
        ui.same_line();
        if ui.button("Reload") {
            self.edited = false;
            self.active = false;
        }
        ui.same_line();
        if ui.button("Copy") {
            ui.set_clipboard_text(&self.text);
        }
        if let (true, Some(Ok(element))) = (apply, parsed) {
            self.edited = false;
            send(Command::Xml(detail.component, element));
        }

        if let Some(error) = &self.error {
            ui.text_colored([1., 0.45, 0.4, 1.], error);
        }
        let hidden = xml::hidden(detail.class, current);
        if !hidden.is_empty() {
            ui.text_wrapped(format!("Not shown because they are at their default, type them to change them: {}", hidden.join(", ")));
        }
        ui.text_disabled("Position and rotation stay with Move and rotate.");
    }
}

impl TweakConfig for EditorToolsTweak {
    const CONFIG_ID: &'static str = "editor_tools";
}

impl Tweak for EditorToolsTweak {
    fn new(builder: &mut super::TweakBuilder) -> anyhow::Result<Self> {
                game::init(builder.region)?;

        let enabled = Arc::new(AtomicBool::new(false));
        let error = Arc::new(Mutex::new(None));
        let (enabled_toggle, error_toggle) = (enabled.clone(), error.clone());
        builder
            .toggle("Editor Tools", ON)
            .tooltip("The vehicle editor pages and everything drawn in the editor and the world.\nCtrl + 'Camera Set Origin' over a part selects it.")
            .config_key("enabled")
            .on_value_changed(move |on| {
                let result = transform_capture::enable_tools(on);
                enabled_toggle.store(on && result.is_ok(), Ordering::Release);
                *error_toggle.lock().unwrap() = result.err().map(|e| format!("{e:#}"));
            })
            .build()?;

        for (name, tooltip, key, defaults, flag) in [
            ("Numbers on Screen", "The numbers of this page in a corner of the editor, also while the menu is hidden.", "stats_on_screen", OFF, &SHOW_STATS),
            ("Will It Float?", "A check in the top right corner of the editor: whether the vehicle floats, how it leans, how deep it sits and what the hull can still carry.\nWorked out from the closed hull and the weight with fluids, for calm water.", "will_it_float", ON, &SHOW_AFLOAT),
            ("Selection Box", "Outlines the selected component.", "selection_box", ON, &SHOW_SELECTION),
            ("Selected Wires", "Draws the wires of the selected component, through blocks.", "selected_wires", ON, &SHOW_WIRES),
            ("All Wires", "Draws every wire of the vehicle, through blocks.", "all_wires", OFF, &SHOW_ALL_WIRES),
            ("Center of Mass", "Marks the center of mass dry (blocks only) and wet (with the fluids in the tanks).", "mass_centers", ON, &SHOW_MASS),
            ("Center of Lift", "Marks where the air lifts the vehicle in level flight: hull, wings and fins.\nSpeed and direction are on the Flight page.", "center_of_lift", ON, &SHOW_LIFT),
            ("All Sub-Bodies", "Marks the center of mass of every sub-body with its dry and wet weight, and its lift while Center of Lift is on.\nFor single ones, use the boxes in the table on this page.", "body_centers", OFF, &SHOW_BODIES),
            ("Radar FOV", "Draws the field of view, pitch and sweep of every radar in the editor, out to its effective range.", "radar_fov", ON, &SHOW_RADARS),
            ("Ocean Line", "Draws the water surface next to the radar FOV in the editor, so that you can compare the radar's pitch with it.\nIt sits where the vehicle floats, or at a height you set on this page.", "ocean_line", ON, &SHOW_OCEAN),
            ("Radar FOV", "The field of view of every radar on spawned vehicles as plain lines, following the radar as it turns.\nHow far away: the slider on this page.", "radar_fov_world", ON, &SHOW_WORLD_RADARS),
            ("Only Radars That Are On", "Leaves out the FOV, direction and targets of radars that are switched off or have no power.\nOn: \"Activate\" is on and it has electricity. Radars without that input only need electricity.", "radar_only_active_world", OFF, &ONLY_ACTIVE),
            ("Radar Direction and Sweep", "One line where the radar points right now, with its angle and speed.", "radar_sweep_world", OFF, &SHOW_WORLD_SWEEPS),
            ("Radar Targets", "Boxes around the vehicles each radar should pick up: in its field of view, within its effective range and heavy enough for the distance.\nGreen: in the beam now. Yellow: within its sweep. Hills in between are not checked.", "radar_targets_world", ON, &SHOW_WORLD_TARGETS),
            ("Weapon Trajectories", "Where each gun and rocket launcher on spawned vehicles would hit, for the way it points and the ammo it holds.\nEnds at sea level: hills and buildings are not checked.", "trajectories_world", ON, &SHOW_WORLD_SHOTS),
            ("Fluid Pipes", "Every pipe run with a fluid, through the blocks, in the color of what is in it. Rings: tanks.\nSelect a pipe or a block on it to see only that run and the logic of the blocks on it.", "pipes_fluid", ON, &SHOW_FLUIDS),
            ("RPS Shafts", "Every pipe run that passes on RPS, and which engine or motor drives it (ringed).\nSelect a pipe or a block on it to see only that run and the logic of the blocks on it.", "pipes_torque", ON, &SHOW_SHAFTS),
            ("Pivots & Hinges", "Draws the area the sub-body of each pivot and hinge sweeps, its limits and its axis.", "joints", ON, &SHOW_JOINTS),
        ] {
            let available = enabled.clone();
            builder
                .toggle(name, defaults)
                .tooltip(tooltip)
                .config_key(key)
                .on_value_changed(move |on| flag.store(on, Ordering::Relaxed))
                .disabled_when(move || !available.load(Ordering::Acquire))
                .build()?;
        }
        for (name, tooltip, key, defaults, words) in [
            ("Text on Screen", "All text of the drawings, in the world and in the editor.\nThe lines and boxes stay.", "text", ON, Words::All),
            ("Radar numbers", "Field of view, pitch and range at each radar beam.", "text_radar_world", ON, Words::Radar),
            ("Sweep numbers", "Where the radar points, how fast it turns and how often it scans.", "text_sweep_world", ON, Words::Sweep),
            ("Target name and distance", "At the box of each target.", "text_target_name", ON, Words::TargetName),
            ("Target strength and state", "How strong the echo is, and whether the last scan found it.", "text_target_state", OFF, Words::TargetState),
            ("Radar ID and data of the target", "The slot of the radar's composite the target is on, and the numbers in it: distance, azimuth, elevation and age.", "text_target_data", ON, Words::TargetData),
            ("Weapon names", "At the muzzle.", "text_weapon", ON, Words::WeaponName),
            ("Impact numbers", "Where the shot lands: distance, flight time, speed, top of the curve, spread.", "text_impact", ON, Words::Impact),
            ("Text: radar FOV", "Field of view, pitch and range at each beam in the editor.", "text_radar", ON, Words::EditorRadar),
            ("Text: ocean line", "Height, pitch and where the beam meets the water.", "text_ocean", ON, Words::EditorOcean),
            ("Text: pivots and hinges", "Limit and reach of each joint.", "text_joints", ON, Words::EditorJoints),
            ("Text: wires", "Names at the ends of the selected wires.", "text_wires", ON, Words::EditorWires),
            ("Text: pipes", "The fluid or the source of the RPS, and the logic of the selected run.", "text_pipes", ON, Words::EditorPipes),
            ("Text: mass and lift", "Names of the marks.", "text_marks", ON, Words::EditorMarks),
        ] {
            let available = enabled.clone();
            let all = matches!(words, Words::All);
            builder
                .toggle(name, defaults)
                .tooltip(tooltip)
                .config_key(key)
                .on_value_changed(move |on| WORDS[words as usize].store(on, Ordering::Relaxed))
                .disabled_when(move || !available.load(Ordering::Acquire) || (!all && !WORDS[0].load(Ordering::Relaxed)))
                .build()?;
        }
        let available = enabled.clone();
        builder
            .slider("Drawn up to (m)", Defaults::new(5000, 5000), 100, 20_000)
            .tooltip("How far away a vehicle may be for its radars to be drawn in the world.\nVehicles the game has unloaded are drawn as they were. To keep them running far away, see the Draw distance page.\nOn somebody else's server it stays at 100 m for vehicles that are not yours.")
            .config_key("world_overlay_distance")
            .on_value_changed(|metres: u32| WORLD_DISTANCE.store(metres, Ordering::Relaxed))
            .disabled_when(move || !available.load(Ordering::Acquire))
            .build()?;

        Ok(Self {
            enabled,
            error,
            search: String::new(),
            sort: Sort::Name,
            editing: 0,
            label: String::new(),
            inputs: Vec::new(),
            step: 1,
            all: false,
            from: [255; 3],
            to: [255; 3],
            attitude: Attitude { forward: 0, speed: 50., pitch: 5. },
            xml: XmlEditor { live: true, ..XmlEditor::default() },
            radar_length: 100.,
            sea: Sea { floats: true, clearance: 0., outline: None },
            world: world::World::default(),
            bodies: BTreeSet::new(),
            bodies_of: 0,
        })
    }

    fn uninit(&mut self) -> anyhow::Result<()> {
        self.enabled.store(false, Ordering::Release);
        let result = transform_capture::enable_tools(false);
        // The DLL cannot unload under a running analysis.
        for _ in 0..1000 {
            if !ANALYSING.load(Ordering::Acquire) {
                break;
            }
            std::thread::sleep(Duration::from_millis(10));
        }
        result
    }

    fn layout(&self, page: Page) -> Option<&'static [&'static str]> {
        Some(match page {
            Page::Vehicle => &["selection_box", "selected_wires", "all_wires", "pipes_fluid", "pipes_torque", "joints", "will_it_float", "stats_on_screen", "# Text", "text", "text_wires", "text_pipes", "text_joints"],
            Page::Flight => &["mass_centers", "center_of_lift", "body_centers", "text_marks"],
            Page::Radars => &["radar_fov", "ocean_line", "text_radar", "text_ocean"],
            Page::World => {
                &["world_overlay_distance", "radar_fov_world", "radar_only_active_world", "radar_sweep_world", "radar_targets_world", "trajectories_world", "# Text around the vehicles", "text", "text_radar_world", "text_sweep_world", "text_target_name", "text_target_state", "text_target_data", "text_weapon", "text_impact"]
            },
            Page::Settings => &["enabled"],
            _ => &[],
        })
    }

    fn page(&mut self, ui: &Ui, page: Page) -> anyhow::Result<bool> {
        if !page.in_editor() && page != Page::World {
            return Ok(false);
        }
        if let Some(error) = &*self.error.lock().unwrap() {
            ui.text_wrapped(format!("Not available: {error}"));
            return Ok(true);
        }
        if !self.enabled.load(Ordering::Acquire) {
            ui.text_wrapped("Switched off. Turn Editor Tools on, on the Settings page.");
            return Ok(true);
        }
        if page == Page::World {
            ui.dummy([0., scaled(ui, 4.)]);
            ui.text_wrapped("Hills and buildings in between are not checked. On somebody else's server only your own vehicles are drawn further than 100 m.");
            return Ok(true);
        }
        let Some(Active { frame, detail, view, flight }) = active() else {
            ui.dummy([0., scaled(ui, 6.)]);
            ui.text_wrapped("Open a vehicle at a workbench to use this page.");
            return Ok(true);
        };
        self.toolbar(ui, view.is_some());
        match page {
            Page::Vehicle => {
                let balance = flight.as_ref().map(|flight| Balance::new(&frame, flight));
                let lift = flight.as_ref().and_then(|flight| flight.lift(self.attitude.conditions(flight)));
                numbers(ui, &frame, balance.as_ref(), lift);
            },
            Page::Selected => self.inspector(ui, detail.as_deref()),
            Page::Components => self.browser(ui, &frame, detail.as_deref()),
            Page::Paint => self.paint(ui, &frame, detail.as_deref()),
            Page::Flight => self.flight(ui, &frame, flight.as_deref()),
            Page::Radars => self.radars(ui, &frame, flight.as_deref(), view.as_ref()),
            _ => {},
        }
        Ok(true)
    }

    fn constant_render(&mut self, ui: &Ui) -> anyhow::Result<()> {
        if !self.enabled.load(Ordering::Acquire) {
            return Ok(());
        }
        if covered() {
            return Ok(());
        }
        let Some(Active { frame, detail, view, flight }) = active() else {
            self.draw_world(ui);
            return Ok(());
        };
        let balance = flight.as_ref().map(|flight| Balance::new(&frame, flight));
        let lift =
            flight.as_ref().and_then(|flight| flight.lift(self.attitude.conditions(flight)));
        let radars = SHOW_RADARS.load(Ordering::Relaxed) && SHOW_OCEAN.load(Ordering::Relaxed) && !frame.radars.is_empty();
        let water = if radars { self.sea.water(&frame, flight.as_deref(), balance.as_ref()) } else { None };
        // Another vehicle starts with none of them marked.
        let vehicle = state().vehicle;
        if self.bodies_of != vehicle {
            self.bodies_of = vehicle;
            self.bodies.clear();
        }
        let all = SHOW_BODIES.load(Ordering::Relaxed);
        let bodies = match &flight {
            Some(flight) if frame.bodies > 1 && (all || !self.bodies.is_empty()) => {
                let mut bodies = BodyBalance::all(&frame, flight, self.attitude.conditions(flight));
                bodies.retain(|body| all || self.bodies.contains(&body.index));
                bodies
            },
            _ => Vec::new(),
        };
        if let Some(view) = &view {
            draw_markers(
                ui,
                view,
                &frame,
                detail.as_deref(),
                balance.as_ref(),
                lift,
                self.radar_length,
                water.as_ref(),
                flight.as_deref(),
                &bodies,
            );
        }
        let mut below = ui.text_line_height_with_spacing() * 3.;
        if let Some(afloat) = flight.as_ref().and_then(|flight| flight.afloat).filter(|_| SHOW_AFLOAT.load(Ordering::Relaxed)) {
            below = float_check(ui, &afloat, below);
        }
        if SHOW_STATS.load(Ordering::Relaxed) {
            stats(ui, &frame, balance.as_ref(), lift, below);
        }
        Ok(())
    }
}

struct Active {
    frame: Arc<Frame>,
    detail: Option<Arc<Detail>>,
    view: Option<View>,
    flight: Option<Arc<Flight>>,
}

/// The editor is open, but shows something else than the vehicle, so nothing may be drawn over it.
pub fn covered() -> bool {
    let state = state();
    state.covered && state.ticked.is_some_and(|ticked| ticked.elapsed() <= STALE)
}

/// Whether a vehicle is open in the vehicle editor.
pub fn in_editor() -> bool {
    active().is_some()
}

fn active() -> Option<Active> {
    let state = state();
    if state.vehicle == 0 || state.ticked?.elapsed() > STALE {
        return None;
    }
    Some(Active {
        frame: state.frame.clone()?,
        detail: state.detail.clone(),
        view: state.view.clone(),
        flight: state.flight.as_ref().map(|(_, flight)| flight.clone()),
    })
}

fn point_text(point: [f64; 3]) -> String {
    // Without "-0.0".
    let [x, y, z] = point.map(|v| (v * 10.).round() / 10. + 0.);
    format!("{x:.1}, {y:.1}, {z:.1}")
}

/// Distance along the flight direction, in words.
fn offset_text(lift: &Lift, balance: &Balance, forward: [f64; 3]) -> String {
    let gap = (0..3)
        .map(|i| (lift.center[i] - balance.wet_center[i] * VOXEL) * forward[i])
        .sum::<f64>();
    if gap.abs() < 0.005 {
        "Lift sits at the wet center of mass".to_owned()
    } else {
        format!(
            "Lift is {:.2} m {} the wet center of mass",
            gap.abs(),
            if gap > 0. { "ahead of" } else { "behind" }
        )
    }
}

/// In a corner of the editor, for those who want it there.
/// The numbers behind the check.
fn float_rows(afloat: &Afloat) -> Vec<(&'static str, String)> {
    let room = afloat.carries - afloat.weighs;
    let mut rows = vec![
        ("Weighs", format!("{:.0}", afloat.weighs)),
        ("Hull carries", format!("{:.0}", afloat.carries)),
        if room >= 0. { ("Can still take", format!("{room:.0}")) } else { ("Too heavy by", format!("{:.0}", -room)) },
    ];
    if let Some(line) = afloat.line {
        rows.push(("Sits in the water", format!("{:.2} m deep", (line - afloat.low) * VOXEL)));
        rows.push(("Hull under water", format!("{:.0} %", afloat.weighs / afloat.carries * 100.)));
    }
    rows
}

/// A tick or a cross with the reason, in the corner. Returns where the next box may start.
fn float_check(ui: &Ui, afloat: &Afloat, top: f32) -> f32 {
    let list = ui.get_background_draw_list();
    let line = ui.text_line_height_with_spacing();
    let good = afloat.line.is_some() && afloat.upright();
    let slanted = good && (afloat.lean.abs() > 8. || afloat.trim.abs() > 8.);
    let color = if !good { [0.98, 0.42, 0.42, 1.] } else if slanted { [0.98, 0.75, 0.3, 1.] } else { [0.45, 0.85, 0.55, 1.] };
    let mut title = afloat.verdict();
    title[..1].make_ascii_uppercase();
    let rows = float_rows(afloat);
    let left = rows.iter().map(|(name, _)| ui.calc_text_size(name)[0]).fold(0., f32::max) + line;
    let right = rows.iter().map(|(_, value)| ui.calc_text_size(value)[0]).fold(0., f32::max);
    #[allow(clippy::cast_precision_loss)]
    let size = [(left + right + line).max(ui.calc_text_size(&title)[0] + line * 2.4), (rows.len() + 1) as f32 * line + line * 0.7];
    let [x, y] = [ui.io().display_size[0] - size[0] - line, top];
    list.add_rect([x, y], [x + size[0], y + size[1]], [0.05, 0.06, 0.08, 0.72]).filled(true).rounding(6.).build();
    list.add_rect([x, y], [x + 4., y + size[1]], color).filled(true).rounding(2.).build();
    let mark = |points: &[[f32; 2]]| {
        for pair in points.windows(2) {
            let at = |p: [f32; 2]| [x + line * (0.55 + p[0]), y + line * (0.35 + p[1])];
            list.add_line(at(pair[0]), at(pair[1]), color).thickness(line * 0.13).build();
        }
    };
    if good {
        mark(&[[0., 0.42], [0.3, 0.72], [0.85, 0.08]]);
    } else {
        mark(&[[0.05, 0.1], [0.75, 0.75]]);
        mark(&[[0.75, 0.1], [0.05, 0.75]]);
    }
    list.add_text([x + line * 1.7, y + line * 0.3], color, title);
    let mut at = y + line * 1.4;
    for (name, value) in rows {
        list.add_text([x + line * 0.55, at], [0.62, 0.66, 0.71, 1.], name);
        list.add_text([x + line * 0.55 + left, at], [0.92, 0.94, 0.96, 1.], value);
        at += line;
    }
    y + size[1] + line * 0.5
}

fn stats(ui: &Ui, frame: &Frame, balance: Option<&Balance>, lift: Option<Lift>, top: f32) {
    let list = ui.get_background_draw_list();
    let rows = rows(frame, balance, lift);
    let line = ui.text_line_height_with_spacing();
    let left = rows.iter().map(|(name, _)| ui.calc_text_size(name)[0]).fold(0., f32::max) + line;
    let right = rows.iter().map(|(_, value)| ui.calc_text_size(value)[0]).fold(0., f32::max);
    #[allow(clippy::cast_precision_loss)]
    let size = [left + right + line, rows.len() as f32 * line + line * 0.6];
    let from = [ui.io().display_size[0] - size[0] - line, top];
    list.add_rect(from, [from[0] + size[0], from[1] + size[1]], [0.05, 0.06, 0.08, 0.65]).filled(true).rounding(6.).build();
    let mut y = from[1] + line * 0.3;
    for (name, value) in rows {
        list.add_text([from[0] + line * 0.5, y], [0.62, 0.66, 0.71, 1.], name);
        list.add_text([from[0] + line * 0.5 + left, y], [0.92, 0.94, 0.96, 1.], value);
        y += line;
    }
}

/// `shown`: the bodies whose marks are switched on.
fn body_table(ui: &Ui, bodies: &[BodyBalance], shown: &mut BTreeSet<usize>) {
    let close = |at: [f64; 3]| point_text(at).replace(", ", " ");
    let mass = |mass: f64| if mass < 1000. { format!("{mass:.1}") } else { format!("{mass:.0}") };
    let flags = TableFlags::BORDERS_INNER_H | TableFlags::SIZING_FIXED_FIT | TableFlags::SCROLL_X;
    #[allow(clippy::cast_precision_loss)]
    let height = ui.frame_height_with_spacing() * (bodies.len().min(10) as f32 + 2.);
    let Some(_table) = ui.begin_table_with_sizing("bodies", 8, flags, [0., height], 0.) else { return };
    for name in ["Show", "Body", "Dry", "Wet", "Dry center", "Wet center", "Lift center", "Lift, N"] {
        ui.table_setup_column(name);
    }
    ui.table_headers_row();
    for body in bodies {
        let balance = &body.balance;
        let lift = body.lift.as_ref();
        ui.table_next_column();
        let all = SHOW_BODIES.load(Ordering::Relaxed);
        let mut on = all || shown.contains(&body.index);
        ui.disabled(all, || {
            if ui.checkbox(format!("##body{}", body.index), &mut on) {
                if on { shown.insert(body.index) } else { shown.remove(&body.index) };
            }
        });
        if ui.is_item_hovered() {
            ui.tooltip_text("Marks the center of mass of this body, and its lift while Center of Lift is on.");
        }
        for text in [
            if body.apart { format!("{}, not joined", body.name()) } else { body.name() },
            mass(balance.dry),
            mass(balance.dry + balance.fluids),
            close(balance.dry_center),
            close(balance.wet_center),
            lift.map_or_else(|| "-".to_owned(), |lift| close(lift.center.map(|v| v / VOXEL))),
            lift.map_or_else(|| "-".to_owned(), |lift| format!("{:.0}", lift.force)),
        ] {
            ui.table_next_column();
            ui.text(text);
        }
    }
}

fn numbers(ui: &Ui, frame: &Frame, balance: Option<&Balance>, lift: Option<Lift>) {
    let Some(_table) = ui.begin_table_with_flags("numbers", 2, TableFlags::BORDERS_INNER_H | TableFlags::SIZING_FIXED_FIT) else {
        return;
    };
    for (name, value) in rows(frame, balance, lift) {
        ui.table_next_column();
        ui.text_disabled(name);
        ui.table_next_column();
        ui.text(value);
    }
}

fn rows(frame: &Frame, balance: Option<&Balance>, lift: Option<Lift>) -> Vec<(&'static str, String)> {
    let [x, y, z] = frame.size;
    let metres = frame.size.map(|v| f64::from(v) * VOXEL);
    let mut rows = vec![
        ("Parts", format!("{} parts, {} voxels", frame.components.len(), frame.voxels)),
        (
            "Bodies, wires",
            format!(
                "{} bod{}, {} wire{}",
                frame.bodies,
                if frame.bodies == 1 { "y" } else { "ies" },
                frame.links.len(),
                plural(frame.links.len())
            ),
        ),
        ("Size", format!("{x} x {y} x {z}  ({:.2} x {:.2} x {:.2} m)", metres[0], metres[1], metres[2])),
        ("Mass, dry", match balance.map_or(0., |balance| frame.mass - balance.dry) {
            apart if apart > 0.05 => format!("{:.1}, and {apart:.1} not joined to it", frame.mass - apart),
            _ => format!("{:.1}", frame.mass),
        }),
    ];
    if let Some(balance) = balance {
        rows.push(("Mass, wet", format!("{:.1}  ({:.1} fluids)", balance.dry + balance.fluids, balance.fluids)));
    }
    rows.push(("Center of mass, dry", point_text(balance.map_or(frame.center_of_mass, |balance| balance.dry_center))));
    if let Some(balance) = balance {
        rows.push(("Center of mass, wet", point_text(balance.wet_center)));
    }
    if let Some(lift) = lift {
        rows.push(("Center of lift", point_text(lift.center.map(|v| v / VOXEL))));
    }
    rows
}

fn float_color(color: Rgb) -> [f32; 3] {
    color.map(|v| f32::from(v) / 255.)
}

#[allow(clippy::cast_possible_truncation, clippy::cast_sign_loss)]
fn byte_color(color: [f32; 3]) -> Rgb {
    color.map(|v| (v.clamp(0., 1.) * 255.).round() as u8)
}

fn edit_color(ui: &Ui, label: &str, color: &mut Rgb) -> bool {
    let mut value = float_color(*color);
    let changed = ui.color_edit3_config(label, &mut value).build();
    if changed {
        *color = byte_color(value);
    }
    changed
}

fn swatch(ui: &Ui, id: impl AsRef<str>, color: Rgb) -> bool {
    let [r, g, b] = float_color(color);
    ui.color_button_config(id, [r, g, b, 1.])
        .flags(ColorEditFlags::NO_ALPHA)
        .size([scaled(ui, 22.); 2])
        .build()
}

fn field_text(value: &Value) -> String {
    match value {
        Value::F32(v) => format!("{v}"),
        Value::I32(v) => format!("{v}"),
        Value::Bool(v) => (if *v { "on" } else { "off" }).to_owned(),
        Value::Text(text) => text.clone(),
        // The text is what the player typed; it can differ from the stored number.
        Value::Property(text, v) => {
            if text.trim().parse::<f32>().is_ok_and(|t| t.to_bits() == v.to_bits()) {
                text.clone()
            } else {
                format!("{v}")
            }
        },
    }
}

fn parse_field(field: &Field, input: &str) -> Option<Value> {
    let number = || input.trim().parse::<f32>().ok().filter(|v| v.is_finite());
    match field.kind {
        Kind::F32 => number().map(Value::F32),
        Kind::Property => number().map(|v| Value::Property(input.trim().to_owned(), v)),
        Kind::Text => Some(Value::Text(input.to_owned())),
        Kind::Bool | Kind::I32 => None,
    }
}

/// "min_lever_value" -> "Min lever value"
fn readable(name: &str) -> String {
    let name = name.strip_prefix("m_").unwrap_or(name).replace('_', " ");
    let mut chars = name.chars();
    chars.next().map_or_else(String::new, |first| first.to_uppercase().chain(chars).collect())
}

impl EditorToolsTweak {
    fn draw_world(&mut self, ui: &Ui) {
        let [beams, sweeps, targets, shots] =
            [&SHOW_WORLD_RADARS, &SHOW_WORLD_SWEEPS, &SHOW_WORLD_TARGETS, &SHOW_WORLD_SHOTS]
                .map(|flag| flag.load(Ordering::Relaxed));
        if !beams && !sweeps && !targets && !shots {
            return;
        }
        let mut nearby = self.world.nearby(f64::from(WORLD_DISTANCE.load(Ordering::Relaxed)), shots);
        if ONLY_ACTIVE.load(Ordering::Relaxed) {
            for near in &mut nearby {
                near.radars.retain(|radar| radar.on);
            }
        }
        let labels = RefCell::default();
        for near in &nearby {
            let painter = Painter {
                list: ui.get_background_draw_list(),
                display: ui.io().display_size,
                view: &near.view,
                labels: &labels,
            };
            for radar in &near.radars {
                let length = radar.beam.range * f64::from(self.radar_length) / 100.;
                if beams {
                    let note = if near.asleep { "\nvehicle unloaded, drawn as it was" } else { "" };
                    painter.radar(radar, length, Words::Radar, note);
                }
                if sweeps {
                    painter.sweep(radar, length);
                }
            }
            for weapon in &near.weapons {
                painter.trajectory(weapon);
            }
        }
        if !targets {
            return;
        }
        let Some(first) = nearby.first() else { return };
        let painter = Painter {
            list: ui.get_background_draw_list(),
            display: ui.io().display_size,
            view: &first.view,
            labels: &labels,
        };
        // One box for a vehicle, however many radars see it.
        let mut best: Vec<(world::Target, usize)> = Vec::new();
        for target in self.world.targets(&nearby) {
            match best.iter_mut().find(|(known, _)| known.vehicle == target.vehicle) {
                Some((known, count)) => {
                    *count += 1;
                    known.found |= target.found;
                    known.contacts.extend(target.contacts.iter().cloned());
                    if (target.in_beam, target.strength) > (known.in_beam, known.strength) {
                        let (found, contacts) = (known.found, std::mem::take(&mut known.contacts));
                        *known = world::Target { found, contacts, ..target.clone() };
                    }
                },
                None => best.push((target.clone(), 1)),
            }
        }
        for (target, count) in &best {
            let radars = if *count > 1 { format!(", {count} radars") } else { String::new() };
            painter.target(target, &radars);
        }
        for contact in &self.world.loose {
            painter.loose(contact);
        }
    }

    fn flight(&mut self, ui: &Ui, frame: &Frame, flight: Option<&Flight>) {
        let Some(flight) = flight else {
            ui.text_disabled("Working it out...");
            return;
        };
        let balance = Balance::new(frame, flight);
        if let Some(_table) = ui.begin_table_with_flags(
            "balance",
            3,
            TableFlags::BORDERS_INNER_H | TableFlags::SIZING_FIXED_FIT,
        ) {
            ui.table_setup_column("");
            ui.table_setup_column("Mass");
            ui.table_setup_column("Center (blocks)");
            ui.table_headers_row();
            for (name, mass, center) in [
                ("Dry", balance.dry, balance.dry_center),
                ("Wet", balance.dry + balance.fluids, balance.wet_center),
            ] {
                ui.table_next_column();
                ui.text(name);
                ui.table_next_column();
                ui.text(format!("{mass:.1}"));
                ui.table_next_column();
                ui.text(point_text(center));
            }
        }
        ui.text_disabled(format!(
            "{} {:.1} of fluid weight",
            if flight.tanks == 1 { "1 tank holds".to_owned() } else { format!("{} tanks hold", flight.tanks) },
            balance.fluids
        ));
        if flight.piped > 0.05 {
            ui.text_disabled(format!("{:.1} more goes into pipes, where it weighs nothing", flight.piped));
        }
        if flight.open_tanks > 0 {
            ui.text_colored(
                [1., 0.75, 0.3, 1.],
                format!(
                    "{} fluid spawner{} not in a closed space, so left empty",
                    flight.open_tanks,
                    if flight.open_tanks == 1 { " is" } else { "s are" }
                ),
            );
        }

        ui.separator();
        let auto = flight.heading().unwrap_or(FORWARD[0].1);
        let auto = FORWARD.iter().find(|(_, v)| *v == auto).map_or("+Z", |(name, _)| name);
        let auto = format!("Automatic ({auto})");
        let names = [auto.as_str(), "+Z", "-Z", "+X", "-X"];
        ui.set_next_item_width(scaled(ui, 160.));
        ui.combo_simple_string("Flies towards", &mut self.attitude.forward, &names);
        ui.set_next_item_width(scaled(ui, 160.));
        ui.slider_config("Speed", 16., 200.).display_format("%.0f m/s").build(&mut self.attitude.speed);
        ui.set_next_item_width(scaled(ui, 160.));
        ui.slider_config("Nose up", -20., 20.).display_format("%.0f deg").build(&mut self.attitude.pitch);

        let conditions = self.attitude.conditions(flight);
        match flight.lift(conditions) {
            Some(lift) => {
                ui.text(format!("Center of lift  {}", point_text(lift.center.map(|v| v / VOXEL))));
                ui.text(format!(
                    "Lift {:.0} N, {:.0} N of it from wings and fins",
                    lift.force, lift.from_wings
                ));
                let weight = (balance.dry + balance.fluids) * 10.;
                if weight > 0. {
                    ui.text(format!("Carries {:.0}% of the wet weight", lift.force / weight * 100.));
                }
                ui.text(offset_text(&lift, &balance, conditions.forward));
            },
            None => ui.text_disabled("Too little lift to place its center"),
        }
        if frame.bodies > 1 {
            ui.spacing();
            ui.text("Sub-bodies");
            let bodies = BodyBalance::all(frame, flight, conditions);
            body_table(ui, &bodies, &mut self.bodies);
            if bodies.iter().any(|body| body.apart) {
                ui.text_wrapped("Not joined: nothing connects it to the main body, so it spawns as a vehicle of its own. The numbers above leave it out.");
            }
        } else if SHOW_BODIES.load(Ordering::Relaxed) {
            ui.text_disabled("This vehicle has no sub-bodies");
        }
        let faces = flight.hulls.iter().map(|hull| hull.faces).sum::<usize>();
        let wings = flight.hulls.iter().map(|hull| hull.wings.len()).sum::<usize>();
        ui.text_disabled(format!("{faces} air-facing surfaces, {wings} wing and fin parts"));
        if frame.components.len() > 30 && faces < 60 {
            ui.text_wrapped("The game only counts one connected skin per body, and here it found a small loose part instead of the hull. The hull gives no lift until that part touches it.");
        }
        ui.text_wrapped("Level flight near sea level. Rotors, propellers, jets and rockets are not part of it.");
    }

    fn radars(&mut self, ui: &Ui, frame: &Frame, flight: Option<&Flight>, view: Option<&View>) {
        ui.set_next_item_width(scaled(ui, 260.));
        ui.slider_config("Drawn length", 1., 100.)
            .display_format("%.0f%% of the effective range")
            .build(&mut self.radar_length);
        if frame.radars.is_empty() {
            ui.text_disabled("No radars on this vehicle.");
            return;
        }
        let balance = flight.map(|flight| Balance::new(frame, flight));
        let mut water = None;
        if SHOW_OCEAN.load(Ordering::Relaxed) {
            ui.checkbox("Ocean line where the vehicle floats", &mut self.sea.floats);
            if ui.is_item_hovered() {
                ui.tooltip_text("From the wet mass and the space inside the hull, lying level and still.\nTurn it off to set the height yourself, for example for an aircraft in flight.");
            }
            if !self.sea.floats {
                ui.set_next_item_width(scaled(ui, 200.));
                Drag::new("Lowest block above water").speed(0.1).range(-200., 40_000.).display_format("%.2f m").build(ui, &mut self.sea.clearance);
            }
            let floats = self.sea.floats;
            match self.sea.water(frame, flight, balance.as_ref()) {
                Some(found) => {
                    let up = (found.height - found.min[1]) * VOXEL;
                    if floats {
                        ui.text_disabled(format!("Floats {up:.2} m deep, water at height {:.1}", found.height));
                    }
                    water = Some(found.height);
                },
                None if flight.is_none() => ui.text_disabled("Working out where it floats"),
                None => ui.text_wrapped("Too heavy for its hull, it would sink. Set the height yourself."),
            }
        }
        for (index, radar) in frame.radars.iter().enumerate() {
            let sweep = match radar.beam.sweep {
                Sweep::Fixed => "fixed".to_owned(),
                Sweep::Full => format!("sweeps all around, {:.0}°/s", radar.beam.turning.abs()),
                Sweep::Limited(limit) => {
                    format!("sweeps ±{limit:.0}°, {:.0}°/s", radar.beam.turning.abs())
                },
                Sweep::Aimed => "aimed by logic".to_owned(),
            };
            if ui.small_button(format!("Select##{index}")) {
                send(Command::Select(radar.address));
            }
            ui.same_line();
            ui.text(&radar.name);
            ui.text_disabled(format!("   {}, {sweep}", beam_text(&radar.beam)));
            if let Some((view, water)) = view.zip(water) {
                let labels = RefCell::default();
                let painter = Painter { list: ui.get_window_draw_list(), display: ui.io().display_size, view, labels: &labels };
                if let Some(outlook) = painter.outlook(radar, water) {
                    ui.text_disabled(format!("   {}\n   {}", outlook.text(), outlook.water_text()));
                }
            }
        }
        ui.text_wrapped("Width x height, pitch and effective range, the same number the radar's menu shows. A narrower beam reaches further. The first radars take their width from a logic input, so the widest is shown here; in the world they show what they are set to.");
    }

    fn toolbar(&mut self, ui: &Ui, camera: bool) {
        let (depth, status) = {
            let state = state();
            let status = state
                .status
                .as_ref()
                .filter(|status| {
                    let seconds = if status.error { 10 } else { 4 };
                    status.since.elapsed() < Duration::from_secs(seconds)
                })
                .map(|status| (status.text.clone(), status.error));
            (state.undo.len(), status)
        };
        ui.disabled(depth == 0, || {
            if ui.button(format!("Undo ({depth})###undo")) {
                send(Command::Undo);
            }
        });
        if ui.is_item_hovered() {
            ui.tooltip_text("Undoes edits made in this menu and with the matrix editor.\nEdits made with the game's own tools are not included.");
        }
        ui.same_line();
        match status {
            Some((text, true)) => ui.text_colored([1., 0.45, 0.4, 1.], text),
            Some((text, false)) => ui.text_colored([0.6, 0.95, 0.6, 1.], text),
            None if !camera => ui.text_disabled("Markers off: camera not recognised"),
            None => ui.text_disabled("Ready"),
        }
        ui.separator();
    }

    #[allow(clippy::too_many_lines)]
    fn inspector(&mut self, ui: &Ui, detail: Option<&Detail>) {
        let Some(detail) = detail else {
            ui.text_wrapped("Nothing selected.");
            ui.text_wrapped("Hold Ctrl and press 'Camera Set Origin' over a component, or pick one from the All parts page.");
            if let Some(why) = transform_capture::ended() {
                ui.text_disabled(format!("Last one deselected: {why}."));
            }
            return;
        };
        let component = detail.component;
        if self.editing != component || self.inputs.len() != detail.fields.len() {
            self.editing = component;
            self.label = detail.label.clone().unwrap_or_default();
            self.inputs = detail.fields.iter().map(|(_, v)| (field_text(v), false)).collect();
        }

        ui.text(&detail.name);
        ui.same_line();
        if ui.small_button("Deselect") {
            transform_capture::clear_capture();
            return;
        }
        ui.text_disabled(format!(
            "{}   mass {}   {} voxel{}   {} on this vehicle",
            detail.key,
            detail.mass,
            detail.cells.len(),
            plural(detail.cells.len()),
            detail.same
        ));

        if detail.label.is_some() {
            ui.set_next_item_width(scaled(ui, -70.));
            let entered = ui
                .input_text("##name", &mut self.label)
                .hint("Custom name")
                .enter_returns_true(true)
                .build();
            ui.same_line();
            if ui.button("Rename") || entered {
                send(Command::Rename(component, self.label.clone()));
            }
        }

        if ui.collapsing_header("Move and rotate", TreeNodeFlags::DEFAULT_OPEN) {
            ui.set_next_item_width(scaled(ui, 110.));
            if ui.input_int("Blocks per step", &mut self.step).build() {
                self.step = self.step.clamp(1, 256);
            }
            for (axis, name) in ["X", "Y", "Z"].into_iter().enumerate() {
                if axis > 0 {
                    ui.same_line_with_spacing(0., 14.);
                }
                for sign in [-1, 1] {
                    let label = format!("{}{name}", if sign < 0 { '-' } else { '+' });
                    if ui.button_with_size(label, [40., 0.]) {
                        let mut by = [0; 3];
                        by[axis] = sign * self.step;
                        send(Command::Move(component, by));
                    }
                    if sign < 0 {
                        ui.same_line();
                    }
                }
            }
            for (axis, name) in ["X", "Y", "Z"].into_iter().enumerate() {
                if axis > 0 {
                    ui.same_line_with_spacing(0., 14.);
                }
                if ui.button_with_size(format!("Turn {name} 90"), [88., 0.]) {
                    send(Command::Rotate(component, axis));
                }
            }
            ui.text_disabled("Wires follow. Blocked moves change nothing.");
        }

        let settings = detail.fields.iter().filter(|(field, _)| !field.is_state()).count();
        if settings > 0 && ui.collapsing_header("Properties", TreeNodeFlags::DEFAULT_OPEN) {
            self.apply_to_all(ui, detail);
            self.field_list(ui, detail, false);
            ui.text_disabled("Not limited to the game's slider range.");
            if detail.class.ends_with("logic_gate") {
                ui.text_wrapped("Gates and sensors share these fields. Only the ones this block has in the game's own menu do something.");
            }
        }
        let states = detail.fields.len() - settings;
        if states > 0
            && ui.collapsing_header(
                format!("Saved simulation state ({states})###state"),
                TreeNodeFlags::empty(),
            )
        {
            if settings == 0 {
                self.apply_to_all(ui, detail);
            }
            self.field_list(ui, detail, true);
        }

        // Open by default where there is no list of properties to edit.
        let (id, open) = if settings == 0 {
            ("XML###xml_only", TreeNodeFlags::DEFAULT_OPEN)
        } else {
            ("XML###xml", TreeNodeFlags::empty())
        };
        if ui.collapsing_header(id, open) {
            self.xml.show(ui, detail);
        }

        if !detail.nodes.is_empty()
            && ui.collapsing_header(
                format!("Logic nodes ({})###nodes", detail.nodes.len()),
                TreeNodeFlags::DEFAULT_OPEN,
            )
        {
            for node in &detail.nodes {
                let (kind, [r, g, b]) = link_kind(node.kind);
                let [r, g, b] = float_color([r, g, b]);
                ui.text_colored([r, g, b, 1.], if node.output { "out" } else { " in" });
                ui.same_line();
                ui.text(format!(
                    "{}  ({kind}, {} wire{})",
                    if node.label.is_empty() { "unnamed" } else { &node.label },
                    node.links,
                    plural(node.links)
                ));
                if ui.is_item_hovered() && !node.description.is_empty() {
                    ui.tooltip_text(&node.description);
                }
            }
            for (link, name) in &detail.links {
                let (kind, _) = link_kind(link.kind);
                ui.bullet_text(format!("{kind} wire to {name}"));
            }
        }
    }

    fn apply_to_all(&mut self, ui: &Ui, detail: &Detail) {
        ui.disabled(detail.same < 2, || {
            let label = if detail.same < 2 {
                "Apply to all of this type###all".to_owned()
            } else {
                format!("Apply to all {} of this type###all", detail.same)
            };
            ui.checkbox(label, &mut self.all);
        });
    }

    fn field_list(&mut self, ui: &Ui, detail: &Detail, states: bool) {
        let component = detail.component;
        let all = self.all && detail.same > 1;
        for (i, (field, value)) in detail.fields.iter().enumerate() {
            if field.is_state() != states {
                continue;
            }
            let _id = ui.push_id_usize(i);
            let set = |value| send(Command::Set { component, field: *field, value, all });
            match value {
                Value::Bool(on) => {
                    let mut on = *on;
                    if ui.checkbox(readable(field.name), &mut on) {
                        set(Value::Bool(on));
                    }
                },
                // Mostly indices into game tables, where a wrong value could crash the game.
                Value::I32(v) => ui.text_disabled(format!("{}: {v}", readable(field.name))),
                _ => {
                    let (input, editing) = &mut self.inputs[i];
                    if !*editing {
                        *input = field_text(value);
                    }
                    ui.set_next_item_width(scaled(ui, 130.));
                    let entered = ui
                        .input_text(readable(field.name), input)
                        .enter_returns_true(true)
                        .auto_select_all(true)
                        .build();
                    let deactivated = ui.is_item_deactivated();
                    *editing = ui.is_item_active();
                    if (entered || deactivated) && *input != field_text(value) {
                        match parse_field(field, input) {
                            Some(value) => set(value),
                            None => {
                                state().status = Some(Status {
                                    text: "Enter a normal number".to_owned(),
                                    error: true,
                                    since: Instant::now(),
                                });
                            },
                        }
                    }
                },
            }
        }
    }

    fn browser(&mut self, ui: &Ui, frame: &Frame, detail: Option<&Detail>) {
        ui.set_next_item_width(scaled(ui, -120.));
        ui.input_text("##search", &mut self.search).hint("Search name, type or label").build();
        ui.same_line();
        if ui.button(if self.sort == Sort::Name { "Sort: name" } else { "Sort: mass" }) {
            self.sort = if self.sort == Sort::Name { Sort::Mass } else { Sort::Name };
        }

        let needle = self.search.trim().to_lowercase();
        let matching: Vec<bool> = frame
            .definitions
            .iter()
            .map(|d| d.name.to_lowercase().contains(&needle) || d.key.contains(&needle))
            .collect();
        let mut rows: Vec<usize> = (0..frame.components.len())
            .filter(|&i| {
                let c = &frame.components[i];
                matching[c.definition]
                    || c.label.as_ref().is_some_and(|l| l.to_lowercase().contains(&needle))
            })
            .collect();
        let definition = |i: usize| &frame.definitions[frame.components[i].definition];
        match self.sort {
            Sort::Name => rows.sort_by(|&a, &b| {
                let key = |i: usize| (&definition(i).name, frame.components[i].position);
                key(a).cmp(&key(b))
            }),
            Sort::Mass => rows.sort_by(|&a, &b| {
                frame.components[b].mass.total_cmp(&frame.components[a].mass)
            }),
        }

        ui.text_disabled(format!("{} of {}", rows.len(), frame.components.len()));
        let flags = TableFlags::SCROLL_Y | TableFlags::ROW_BG | TableFlags::RESIZABLE;
        let Some(_table) = ui.begin_table_with_flags("list", 3, flags) else {
            return;
        };
        ui.table_setup_column("Name");
        for (name, width) in [("Position", scaled(ui, 100.)), ("Mass", scaled(ui, 45.))] {
            let mut column = TableColumnSetup::new(name);
            column.flags = TableColumnFlags::WIDTH_FIXED;
            column.init_width_or_weight = width;
            ui.table_setup_column_with(column);
        }
        ui.table_setup_scroll_freeze(0, 1);
        ui.table_headers_row();
        #[allow(clippy::cast_possible_truncation, clippy::cast_possible_wrap)]
        let clipper = ListClipper::new(rows.len() as i32).begin(ui);
        for row in clipper.iter() {
            #[allow(clippy::cast_sign_loss)]
            let component = &frame.components[rows[row as usize]];
            let name = &frame.definitions[component.definition].name;
            let title =
                component.label.as_ref().map_or_else(|| name.clone(), |l| format!("{l}  ({name})"));
            ui.table_next_row();
            ui.table_next_column();
            // The snapshot is replaced while a mouse button is down, the address stays.
            let _id = ui.push_id_usize(component.address);
            if ui
                .selectable_config(&title)
                .selected(detail.is_some_and(|d| d.component == component.address))
                .flags(SelectableFlags::SPAN_ALL_COLUMNS)
                .build()
            {
                send(Command::Select(component.address));
            }
            ui.table_next_column();
            let [x, y, z] = component.position;
            ui.text(format!("{x}, {y}, {z}"));
            ui.table_next_column();
            ui.text(format!("{}", component.mass));
        }
    }

    fn paint(&mut self, ui: &Ui, frame: &Frame, detail: Option<&Detail>) {
        ui.text("Replace a color on the whole vehicle");
        ui.set_next_item_width(scaled(ui, 200.));
        edit_color(ui, "Find", &mut self.from);
        ui.set_next_item_width(scaled(ui, 200.));
        edit_color(ui, "Replace with", &mut self.to);
        let uses = frame.palette.iter().find(|(c, _)| *c == self.from).map_or(0, |(_, n)| *n);
        ui.disabled(uses == 0 || self.from == self.to, || {
            if ui.button(format!("Recolor {uses} component{}###recolor", plural(uses as usize))) {
                send(Command::Recolor { from: self.from, to: self.to });
            }
        });

        ui.separator();
        ui.text(format!("Colors in use ({})", frame.palette.len()));
        ui.text_disabled("Click: find.  Right click: replace with.");
        ui.child_window("palette").size([0., scaled(ui, 150.)]).build(|| {
            #[allow(clippy::cast_possible_truncation, clippy::cast_sign_loss)]
            let per_row = ((ui.content_region_avail()[0] / scaled(ui, 30.)) as usize).max(1);
            for (i, &(color, count)) in frame.palette.iter().take(400).enumerate() {
                if i % per_row != 0 {
                    ui.same_line_with_spacing(0., 8.);
                }
                let _id = ui.push_id_usize(i);
                if swatch(ui, "##color", color) {
                    self.from = color;
                }
                if ui.is_item_hovered() {
                    let [r, g, b] = color;
                    ui.tooltip_text(format!(
                        "#{r:02X}{g:02X}{b:02X}: {count} component{}",
                        plural(count as usize)
                    ));
                    if ui.is_mouse_clicked(hudhook::imgui::MouseButton::Right) {
                        self.to = color;
                    }
                }
            }
        });

        ui.separator();
        let Some(detail) = detail else {
            ui.text_disabled("Select a component to change its own colors.");
            return;
        };
        ui.text(format!("Colors of {}", detail.name));
        for slot in 0..3 {
            let _id = ui.push_id_usize(slot);
            let [r, g, b, _] = detail.colors[slot];
            swatch(ui, "##slot", [r, g, b]);
            ui.same_line();
            if ui.button(format!("Set color {} to 'Replace with'", slot + 1)) {
                send(Command::Paint { component: detail.component, slot, color: self.to });
            }
        }
    }
}

#[cfg(feature = "selftest")]
pub mod selftest;
