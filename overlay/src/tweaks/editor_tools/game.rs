//! Engine side of the Editor Tools. Everything in here runs on the editor thread, from the editor's
//! own tick, so the vehicle cannot change underneath it. The HUD only sees copies.

use std::{
    collections::{HashMap, HashSet},
    ffi::{c_char, CStr, CString},
    mem::size_of,
    sync::OnceLock,
};

use anyhow::{ensure, Context, Result};
use memory_rs::{generate_aob_pattern, internal::memory_region::MemoryRegion};
use winapi::um::winnt::{IMAGE_DOS_HEADER, IMAGE_NT_HEADERS64};

use super::fields::{Field, Kind, FIELDS};
use super::xml::{self, Element};
use super::flight::{self, Door, Fin, Fluid, Geometry, Part, Surface};
use super::pipes::{self, Plumbing, Port};
use crate::tweaks::transform_edit::{
    transform_capture::{
        cell, instance_cells, instance_surfaces, occupied_cells, read, rebuild_mesh, relocate, Native, Point, Ring,
    },
    Matrix,
};
use crate::tweaks::MemoryRegionExt;
use crate::types::ComponentBase;

/// PE timestamp of the stormworks64.exe (v1.15.33) these offsets were read from.
pub const SUPPORTED_BUILD: u32 = 0x6B21_AD68;
/// The matching server64.exe has identical object layouts. The self test runs in it.
#[cfg(feature = "selftest")]
const SERVER_BUILD: u32 = 0x6B21_ADEC;

/// Metres per voxel.
pub const VOXEL: f64 = 0.25;

const COMPONENT_COLORS: usize = 0x60; // 3 paint colors, then the additive color
const COMPONENT_SURFACES: usize = 0x70; // {u32* colors, u32 count}
const COMPONENT_NAME: usize = 0xA8; // only on NAMED_CLASS
pub const NAMED_CLASS: &str = "c_scene_vehicle_component_dynamic_base";
/// Blocks with nodes. Pipes and ladders have a name but end before the node lists.
pub const NODES_CLASS: &str = "c_scene_vehicle_component_extended_base";
pub const MICROCONTROLLER_CLASS: &str = "c_scene_vehicle_component_microprocessor";
const MICROCONTROLLER_NAME: usize = 0x168;
const MICROCONTROLLER_NODES: usize = 0x190; // ring of node pointers

pub const BODY_RENDER_TRANSFORM: usize = 0x270; // f32 4x4
const VEHICLE_LINKS: usize = 0x50;
const LINK_STRIDE: usize = 0x30;
const LINK_KIND: usize = 0x28;
pub const VEHICLE_TRANSFORM: usize = 0x190; // f64 4x4

const DEFINITION_NODES: usize = 0x78;
const NODE_STRIDE: usize = 0x40;
const DEFINITION_KEY: usize = 0x288;
pub const DEFINITION_NAME: usize = 0x298;
const DEFINITION_MASS: usize = 0x2B0;
const DEFINITION_SURFACES: usize = 0x48; // visible surfaces, ring of pointers; a round one is a pipe connection
const DEFINITION_FACES: usize = 0x60; // buoyancy surfaces, ring of pointers
pub const DEFINITION_MIRROR: usize = 0x40; // bits 0..2: this placed variant is mirrored in x, y, z
pub const DEFINITION_TYPE: usize = 0x2AC;
const DEFINITION_CONSTRAINT: usize = 0x33C; // 0 = hinge, 1 = slider
const DEFINITION_PIVOT: usize = 0x340; // f32 x3, metres
const DEFINITION_CHILD: usize = 0x358; // where the other half sits, voxels
const DEFINITION_CHILD_NAME: usize = 0x368;
const DEFINITION_CONSTRAINT_AXIS: usize = 0x388;
const DEFINITION_RANGE: usize = 0x38C; // turns, both ways together
const DEFINITION_DOOR: usize = 0xE0C; // normal, side, up, reach side, reach up, base
const DEFINITION_FIN_AXIS: usize = 0xE50;
const DEFINITION_FIN_NORMAL: usize = 0xE5C;
const DEFINITION_FIN_LIMITS: usize = 0xE68;
const DEFINITION_LOGIC_TYPE: usize = 0xE70;
const DEFINITION_LOGIC_SUBTYPE: usize = 0xE74;
const DEFINITION_FIN_AREA: usize = 0xEC4;
const DEFINITION_FLUID_TYPE: usize = 0xECC;
const DEFINITION_RADAR_RANGE: usize = 0x2CAC;
const DEFINITION_RADAR_SPEED: usize = 0x2CB0; // radians per tick
pub const DEFINITION_RADAR_TYPE: usize = 0x2CCC; // 1 = missile seeker, looks along +Y
const DEFINITION_FIN_TYPE: usize = 0x2CDC; // 1 = wing

const FLUID_TYPE: usize = 0x588;
const FLUID_FILL: usize = 0x590;

/// Block types in definition files.
const TYPE_MULTIBODY: i32 = 7;
const TYPE_FIN: i32 = 18;
const TYPE_FLUID: i32 = 24;
const TYPE_PUMP: i32 = 25;
const TYPE_BELT: i32 = 44;
const LINK_ROPE: u32 = 8;
const TYPE_PIPE: i32 = 6;
/// In a cell of a definition: the sides a pipe through it opens to.
const CELL_PIPES: usize = 0x38;
pub const TYPE_LOGIC: i32 = 16;
pub const TYPE_RADAR: i32 = 56;
const LOGIC_RADAR: i32 = 50;

/// `mm_camera_perspective` inside the editor.
const EDITOR_CAMERA: usize = 0x78;
pub const CAMERA_WORLD: usize = 0x8; // f64 4x4: right, up, forward, position
pub const CAMERA_FOV: usize = 0x278; // f32, vertical, radians

/// Closest depth that is still drawn, metres.
pub const NEAR: f64 = 0.05;

type AssignFn = unsafe extern "system" fn(usize, *const c_char) -> usize;
static ASSIGN: OnceLock<AssignFn> = OnceLock::new();

pub type Mat4 = [f64; 16];
pub type Rgb = [u8; 3];

/// Refuses game builds whose layout was not checked, then locates the engine's string assignment
/// (text has to live in the engine's own heap).
pub fn init(region: &MemoryRegion) -> Result<()> {
    let build = unsafe {
        let dos = &*(region.start_address as *const IMAGE_DOS_HEADER);
        let nt = region.start_address + dos.e_lfanew as usize;
        (*(nt as *const IMAGE_NT_HEADERS64)).FileHeader.TimeDateStamp
    };
    #[cfg(feature = "selftest")]
    let supported = build == SUPPORTED_BUILD || build == SERVER_BUILD;
    #[cfg(not(feature = "selftest"))]
    let supported = build == SUPPORTED_BUILD;
    ensure!(
        supported,
        "Editor Tools only support Stormworks v1.15.33 (build {SUPPORTED_BUILD:08X}), \
         but this game is build {build:08X}. The other tweaks are unaffected."
    );

    #[rustfmt::skip]
    let assign = region.scan_aob_single(&generate_aob_pattern![
        0x48, 0x89, 0x5c, 0x24, 0x08,             // MOV   [RSP+8],RBX
        0x57,                                     // PUSH  RDI
        0x48, 0x83, 0xec, 0x20,                   // SUB   RSP,0x20
        0x48, 0x8b, 0xda,                         // MOV   RBX,RDX
        0x48, 0x8b, 0xf9,                         // MOV   RDI,RCX
        0x48, 0xc7, 0xc0, 0xff, 0xff, 0xff, 0xff, // MOV   RAX,-1
        0x48, 0xff, 0xc0,                         // INC   RAX
        0x80, 0x3c, 0x02, 0x00,                   // CMP   byte ptr [RDX+RAX],0
        0x75, 0xf7,                               // JNE   -9
        0x8d, 0x50, 0x01,                         // LEA   EDX,[RAX+1]
        0x89, 0x41, 0x08,                         // MOV   [RCX+8],EAX
        0xe8                                      // CALL  reserve
    ]).context("Error finding string assignment")?;
    let _ = ASSIGN.set(unsafe { std::mem::transmute::<usize, AssignFn>(assign) });
    Ok(())
}

// ---- engine objects ------------------------------------------------------------------------

pub unsafe fn text(address: usize) -> String {
    let data = read::<usize>(address, 0);
    let len = read::<u32>(address, 8) as usize;
    let capacity = read::<u32>(address, 12) as usize;
    if data == 0 || len >= capacity || len > 65536 {
        return String::new();
    }
    let bytes = std::slice::from_raw_parts(data as *const u8, len);
    String::from_utf8_lossy(bytes).into_owned()
}

unsafe fn set_text(address: usize, value: &str) -> Result<(), &'static str> {
    let value = CString::new(value).map_err(|_| "Text cannot contain a NUL character")?;
    let assign = ASSIGN.get().ok_or("String assignment not found")?;
    assign(address, value.as_ptr());
    Ok(())
}

/// MSVC RTTI: the object's class followed by all of its bases.
pub unsafe fn classes(object: usize) -> Vec<&'static str> {
    let locator = read::<usize>(read::<usize>(object, 0) - 8, 0);
    let base = locator - read::<u32>(locator, 0x14) as usize;
    let hierarchy = base + read::<u32>(locator, 0x10) as usize;
    let count = read::<u32>(hierarchy, 8).min(64) as usize;
    let array = base + read::<u32>(hierarchy, 12) as usize;
    (0..count)
        .map(|i| {
            let descriptor = base + read::<u32>(array, i * 4) as usize;
            let kind = base + read::<u32>(descriptor, 0) as usize;
            // ".?AVname@@"
            let name = CStr::from_ptr((kind + 0x14) as *const c_char);
            name.to_str().unwrap_or("").trim_end_matches("@@")
        })
        .collect()
}

unsafe fn ring_pointers(ring: Ring) -> Vec<usize> {
    if !ring.valid() {
        return Vec::new();
    }
    ring.entries(size_of::<usize>()).map(|entry| read(entry, 0)).collect()
}

unsafe fn bodies(vehicle: usize) -> Vec<usize> {
    ring_pointers(read(vehicle, 0))
}

pub unsafe fn definition_of(component: usize) -> usize {
    (*(component as *const ComponentBase)).flip_type as usize
}

unsafe fn matrix_of(component: usize) -> Matrix {
    (*(component as *const ComponentBase)).matrix
}

fn rotate(matrix: Matrix, local: [f64; 3]) -> [f64; 3] {
    std::array::from_fn(|axis| {
        (0..3).map(|i| local[i] * f64::from(matrix[i * 3 + axis])).sum::<f64>()
    })
}

// ---- snapshots for the HUD -----------------------------------------------------------------

pub struct Definition {
    address: usize,
    pub name: String,
    pub key: String,
    pub mass: f32,
    pub count: u32,
    shape: Shape,
}

/// Bounds and center of the occupied voxels, relative to the component.
#[derive(Clone, Copy)]
struct Shape {
    min: [f64; 3],
    max: [f64; 3],
    center: [f64; 3],
    cells: u32,
}

/// Microcontrollers share one definition mass per voxel, whatever their size.
fn mass_of(definition_mass: f32, own_shape: bool, cells: u32) -> f32 {
    #[allow(clippy::cast_precision_loss)]
    if own_shape {
        definition_mass * cells as f32
    } else {
        definition_mass
    }
}

pub struct Component {
    pub address: usize,
    pub definition: usize,
    pub position: Point,
    pub mass: f32,
    pub label: Option<String>,
}

#[derive(Clone, Copy)]
pub struct Link {
    pub ends: [(Point, usize); 2],
    /// The component at each end, 0 if there is none.
    pub owners: [usize; 2],
    pub kind: u32,
}

/// A joint that turns: hinges and pivots. Voxel coordinates.
#[derive(Clone)]
pub struct Joint {
    /// The body that stays put.
    pub body: usize,
    /// The body that turns.
    pub turns: Option<usize>,
    pub pivot: [f64; 3],
    pub axis: [f64; 3],
    /// Where the turning body points at angle zero, perpendicular to the axis.
    pub zero: [f64; 3],
    /// From the axis to the end of the turning body.
    pub reach: f64,
    /// Degrees to either side, `None` when it spins freely.
    pub limit: Option<f64>,
}

#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Sweep {
    Fixed,
    Full,
    /// Degrees to either side.
    Limited(f64),
    /// Aimed by logic.
    Aimed,
}

/// What a radar looks at. Angles in degrees, FOV is the full width.
#[derive(Clone, PartialEq, Debug)]
pub struct Beam {
    pub fov: [f64; 2],
    /// The FOV comes from a logic input, so this is the widest it can be.
    pub widest: bool,
    pub yaw: f64,
    pub pitch: f64,
    pub sweep: Sweep,
    /// Degrees per second, positive to the right. Zero when it does not sweep by itself.
    pub turning: f64,
    /// Ticks between two scans, from the running game.
    pub interval: Option<i32>,
    /// Metres. For the radars with FOV settings this is the "Effective Range" of their menu.
    pub range: f64,
}

/// Voxel coordinates.
#[derive(Clone)]
pub struct Radar {
    pub address: usize,
    pub name: String,
    pub body: usize,
    pub position: [f64; 3],
    pub right: [f64; 3],
    pub up: [f64; 3],
    pub forward: [f64; 3],
    pub beam: Beam,
    /// Switched on and with power, by the check the game makes before it lets a radar scan.
    pub on: bool,
}

impl Radar {
    /// A spot `length` voxels away. `across` and `along` run from -1 to 1 over the field of view.
    pub fn point(&self, yaw: f64, across: f64, along: f64, length: f64) -> [f64; 3] {
        let mix = |parts: [([f64; 3], f64); 3]| -> [f64; 3] {
            std::array::from_fn(|i| parts.iter().map(|(v, k)| v[i] * k).sum())
        };
        let (sin_pitch, cos_pitch) = self.beam.pitch.to_radians().sin_cos();
        let (sin, cos) = yaw.to_radians().sin_cos();
        let level = mix([(self.forward, cos), (self.right, sin), (self.up, 0.)]);
        let side = mix([(self.right, cos), (self.forward, -sin), (self.up, 0.)]);
        let ahead = mix([(level, cos_pitch), (self.up, sin_pitch), (side, 0.)]);
        let above = mix([(self.up, cos_pitch), (level, -sin_pitch), (side, 0.)]);
        // Edges of the FOV are planes through the radar, as in the game's own test.
        let half = |fov: f64| (fov / 2.).min(85.).to_radians().tan();
        let aim = mix([
            (ahead, 1.),
            (side, across * half(self.beam.fov[0])),
            (above, along * half(self.beam.fov[1])),
        ]);
        let scale = length / flight::dot(aim, aim).sqrt();
        std::array::from_fn(|i| self.position[i] + aim[i] * scale)
    }

    /// Whether a direction from the radar, in the axes of its body, is within the field of view.
    pub fn holds(&self, yaw: f64, d: [f64; 3]) -> bool {
        let (sin_pitch, cos_pitch) = self.beam.pitch.to_radians().sin_cos();
        let (sin, cos) = yaw.to_radians().sin_cos();
        let [right, up, forward] = [self.right, self.up, self.forward].map(|axis| flight::dot(d, axis));
        let level = forward * cos + right * sin;
        let side = right * cos - forward * sin;
        let ahead = level * cos_pitch + up * sin_pitch;
        let above = up * cos_pitch - level * sin_pitch;
        let half = |fov: f64| (fov / 2.).min(89.).to_radians().tan();
        ahead > 0. && side.abs() < ahead * half(self.beam.fov[0]) && above.abs() < ahead * half(self.beam.fov[1])
    }

    pub fn arc(&self, from: f64, to: f64, along: f64, length: f64) -> Vec<[f64; 3]> {
        #[allow(clippy::cast_possible_truncation, clippy::cast_sign_loss)]
        let steps = ((to - from).abs() / 5.).ceil().clamp(1., 72.) as u32;
        (0..=steps)
            .map(|i| from + (to - from) * f64::from(i) / f64::from(steps))
            .map(|yaw| self.point(yaw, 0., along, length))
            .collect()
    }
}

pub struct Frame {
    pub joints: Vec<Joint>,
    pub radars: Vec<Radar>,
    /// Blocks as the flight model needs them.
    pub flight: flight::Input,
    pub components: Vec<Component>,
    pub definitions: Vec<Definition>,
    pub links: Vec<Link>,
    pub palette: Vec<(Rgb, u32)>,
    pub bodies: usize,
    /// Dry mass of each body and its center, in voxel coordinates.
    pub masses: Vec<(f64, [f64; 3])>,
    pub voxels: u64,
    pub mass: f64,
    /// Voxel coordinates.
    pub center_of_mass: [f64; 3],
    pub size: Point,
}

pub struct Node {
    pub label: String,
    pub description: String,
    pub kind: u32,
    pub output: bool,
    pub links: usize,
}

#[derive(Clone, PartialEq, Debug)]
pub enum Value {
    F32(f32),
    I32(i32),
    Bool(bool),
    Text(String),
    Property(String, f32),
}

pub struct Detail {
    pub component: usize,
    #[cfg(feature = "selftest")]
    pub definition: usize,
    pub name: String,
    pub key: String,
    pub class: &'static str,
    pub label: Option<String>,
    pub mass: f32,
    pub body: usize,
    pub same: u32,
    pub cells: Vec<Point>,
    pub colors: [[u8; 4]; 4],
    pub nodes: Vec<Node>,
    pub fields: Vec<(&'static Field, Value)>,
    /// The block as it would be saved. `None` for microcontrollers, whose whole program is in there.
    pub xml: Option<Element>,
    /// Wires attached to this component; the far end carries the other component's name.
    pub links: Vec<(Link, String)>,
}

#[derive(Clone)]
pub struct View {
    camera: Mat4,
    /// 1 / tan(fov / 2)
    focal: f64,
    pub vehicle: Mat4,
    pub bodies: Vec<Mat4>,
}

unsafe fn shape(cells: Ring, game: &Native) -> Shape {
    let (mut min, mut max, mut sum, mut count) = ([0f64; 3], [0f64; 3], [0f64; 3], 0u32);
    if cells.valid() {
        (min, max) = ([f64::MAX; 3], [f64::MIN; 3]);
        for entry in cells.entries(game.layout.stride) {
            let local = read::<Point>(entry, 0).map(f64::from);
            for axis in 0..3 {
                min[axis] = min[axis].min(local[axis]);
                max[axis] = max[axis].max(local[axis]);
                sum[axis] += local[axis];
            }
            count += 1;
        }
    }
    Shape { min, max, center: sum.map(|v| v / f64::from(count.max(1))), cells: count }
}

unsafe fn define(address: usize, game: &Native) -> Definition {
    let key = text(address + DEFINITION_KEY);
    let mut name = text(address + DEFINITION_NAME);
    if name.is_empty() {
        name.clone_from(&key);
    }
    Definition {
        address,
        name,
        key,
        mass: read(address, DEFINITION_MASS),
        count: 0,
        shape: shape(read(address, game.layout.definition_cells), game),
    }
}

fn mirror(flags: u8) -> [i32; 3] {
    [1, 2, 4].map(|bit| if flags & bit != 0 { -1 } else { 1 })
}

unsafe fn faces(ring: Ring) -> Vec<Surface> {
    ring_pointers(ring)
        .into_iter()
        .map(|surface| Surface {
            cell: read(surface, 0),
            side: read(surface, 0xC),
            matrix: read(surface, 0x14),
            shape: read(surface, 0x38),
        })
        .collect()
}

/// Cells with a pipe through them, and the sides it opens to.
unsafe fn open_sides(cells: Ring, game: &Native) -> Vec<(Point, u32)> {
    if !cells.valid() || game.layout.stride <= CELL_PIPES {
        return Vec::new();
    }
    cells
        .entries(game.layout.stride)
        .map(|cell| (read(cell, 0), read::<u32>(cell, CELL_PIPES) & 63))
        .filter(|(_, sides)| *sides != 0)
        .collect()
}

unsafe fn geometry(definition: usize, class: &str, game: &Native) -> Geometry {
    let kind = read::<i32>(definition, DEFINITION_TYPE);
    let voxels = f64::from(read::<Ring>(definition, game.layout.definition_cells).count);
    let door = DEFINITION_DOOR;
    let is_door = matches!(
        class.strip_prefix("c_scene_vehicle_component_"),
        Some("door" | "door_manual" | "door_manual_sliding" | "door_dock")
    );
    Geometry {
        surfaces: faces(read(definition, DEFINITION_FACES)),
        mirror: mirror(read(definition, DEFINITION_MIRROR)),
        fin: (kind == TYPE_FIN).then(|| {
            let [low, high] = read::<[f32; 2]>(definition, DEFINITION_FIN_LIMITS);
            Fin {
                area: read(definition, DEFINITION_FIN_AREA),
                axis: read(definition, DEFINITION_FIN_AXIS),
                normal: read(definition, DEFINITION_FIN_NORMAL),
                angle: (low + high) / 2.,
                wing: read::<i32>(definition, DEFINITION_FIN_TYPE) == 1,
            }
        }),
        door: is_door.then(|| Door {
            normal: read(definition, door),
            side: read(definition, door + 0xC),
            up: read(definition, door + 0x18),
            reach: read(definition, door + 0x24),
            base: read(definition, door + 0x2C),
        }),
        fluid: match read::<i32>(definition, DEFINITION_FLUID_TYPE) {
            _ if kind != TYPE_FLUID => Fluid::None,
            7 => Fluid::Spawner,
            8 => Fluid::Tank(voxels * 1.5625),
            20 => Fluid::Bottle(voxels * 1.5625),
            _ => Fluid::None,
        },
        pipe: kind == TYPE_PIPE,
        openings: ring_pointers(read(definition, DEFINITION_SURFACES))
            .into_iter()
            .filter(|&surface| {
                let [shape, link] = read::<[i32; 2]>(surface, 0x38);
                shape == 3 && link == if kind == TYPE_PIPE { 1 } else { 2 }
            })
            .map(|surface| (read(surface, 0), read(surface, 0xC)))
            .collect(),
        open: open_sides(read(definition, game.layout.definition_cells), game),
        plumbing: plumbing(definition, kind),
    }
}

unsafe fn plumbing(definition: usize, kind: i32) -> Plumbing {
    let nodes: Ring = read(definition, DEFINITION_NODES);
    let nodes: Vec<usize> = if nodes.valid() { nodes.entries(NODE_STRIDE).collect() } else { Vec::new() };
    Plumbing {
        name: text(definition + DEFINITION_NAME),
        engine: matches!(kind, 5 | 34 | 52 | 53),
        closed: kind == 5,
        pump: kind == TYPE_PUMP || text(definition + DEFINITION_NAME).contains("Pump"),
        ports: nodes
            .into_iter()
            .filter_map(|node| {
                let kind = match read::<i32>(node, 0x34) {
                    2 => pipes::TORQUE,
                    3 => pipes::FLUID,
                    _ => return None,
                };
                Some(Port { kind, label: text(node), about: text(node + 0x10), cell: read(node, 0x20) })
            })
            .collect(),
        openings: ring_pointers(read(definition, DEFINITION_SURFACES))
            .into_iter()
            .map(|surface| (read(surface, 0), read(surface, 0xC), read::<[i32; 2]>(surface, 0x38)))
            .filter(|(_, side, [shape, link])| (0..6).contains(side) && *shape == 3 && (1..=2).contains(link))
            .map(|(cell, side, [_, link])| (cell, side, link))
            .collect(),
        other: (kind == TYPE_MULTIBODY && !text(definition + DEFINITION_CHILD_NAME).is_empty()).then(|| {
            let sign = mirror(read(definition, DEFINITION_MIRROR));
            let child = read::<Point>(definition, DEFINITION_CHILD);
            std::array::from_fn(|i| child[i] * sign[i])
        }),
    }
}

/// The joint, and the voxel its other half sits in.
unsafe fn joint(
    definition: usize,
    body: usize,
    position: Point,
    matrix: Matrix,
) -> Option<(Joint, Point)> {
    let child = read::<Point>(definition, DEFINITION_CHILD);
    let axis = read::<i32>(definition, DEFINITION_CONSTRAINT_AXIS);
    if read::<i32>(definition, DEFINITION_TYPE) != TYPE_MULTIBODY
        || read::<i32>(definition, DEFINITION_CONSTRAINT) != 0
        // Only the half that the player places carries the name of the other one.
        || text(definition + DEFINITION_CHILD_NAME).is_empty()
        || !(0..3).contains(&axis)
    {
        return None;
    }
    let sign = mirror(read(definition, DEFINITION_MIRROR)).map(f64::from);
    #[allow(clippy::cast_sign_loss)]
    let axis = axis as usize;
    // The other half, or straight ahead when it sits on the axis.
    let mut zero = child.map(f64::from);
    zero[axis] = 0.;
    if zero == [0.; 3] {
        zero[if axis == 2 { 1 } else { 2 }] = 1.;
    }
    let length = zero.iter().map(|v| v * v).sum::<f64>().sqrt();
    let pivot = read::<[f32; 3]>(definition, DEFINITION_PIVOT).map(f64::from);
    let turn = |v: [f64; 3]| rotate(matrix, std::array::from_fn(|i| v[i] * sign[i]));
    let (origin, offset) = (position.map(f64::from), turn(pivot.map(|v| v / VOXEL)));
    let range = f64::from(read::<f32>(definition, DEFINITION_RANGE));
    #[allow(clippy::cast_possible_truncation)]
    let other = {
        let offset = turn(child.map(f64::from)).map(|v| v.round() as i32);
        std::array::from_fn(|i| position[i] + offset[i])
    };
    let joint = Joint {
        body,
        turns: None,
        reach: 4.,
        pivot: std::array::from_fn(|i| origin[i] + offset[i]),
        axis: turn(std::array::from_fn(|i| if i == axis { 1. } else { 0. })),
        zero: turn(zero.map(|v| v / length)),
        limit: (range > 0. && range < 1.).then_some(range * 180.),
    };
    Some((joint, other))
}

/// Finds out which side of each joint turns and how far that body reaches from the axis.
fn swing(joints: &mut [Joint], masses: &[f64], boxes: &[Vec<[[f64; 3]; 2]>]) {
    // The heaviest body counts as the one that stays put, everything else hangs on it.
    let root = (0..masses.len()).max_by(|&a, &b| masses[a].total_cmp(&masses[b]).then(b.cmp(&a)));
    let Some(root) = root else { return };
    let mut depth = vec![usize::MAX; masses.len()];
    depth[root] = 0;
    let mut open = std::collections::VecDeque::from([root]);
    while let Some(body) = open.pop_front() {
        for joint in joints.iter() {
            let Some(other) = joint.turns else { continue };
            for (from, to) in [(joint.body, other), (other, joint.body)] {
                if from == body && depth[to] == usize::MAX {
                    depth[to] = depth[body] + 1;
                    open.push_back(to);
                }
            }
        }
    }
    for joint in joints {
        let Some(other) = joint.turns else { continue };
        if depth[joint.body] > depth[other] {
            joint.turns = Some(std::mem::replace(&mut joint.body, other));
        }
        let turning = joint.turns.unwrap_or(other);

        // Every corner of every block, seen along the axis.
        let away = |corner: usize, [min, max]: &[[f64; 3]; 2]| -> ([f64; 3], f64) {
            let from: [f64; 3] = std::array::from_fn(|i| {
                (if corner >> i & 1 == 1 { max[i] } else { min[i] }) - joint.pivot[i]
            });
            let along: f64 = (0..3).map(|i| from[i] * joint.axis[i]).sum();
            let flat: [f64; 3] = std::array::from_fn(|i| from[i] - along * joint.axis[i]);
            (flat, flat.iter().map(|v| v * v).sum::<f64>().sqrt())
        };
        let corners = || boxes[turning].iter().flat_map(|b| (0..8).map(|c| away(c, b)));
        let reach = corners().map(|(_, length)| length).fold(0., f64::max);
        if reach < 0.1 {
            continue;
        }
        joint.reach = reach;
        // Where its end is. A body that reaches equally far all around keeps the block's direction.
        let mut end = [0.; 3];
        for (flat, _) in corners().filter(|(_, length)| *length > reach - 0.5) {
            for axis in 0..3 {
                end[axis] += flat[axis] / reach;
            }
        }
        let count = corners().filter(|(_, length)| *length > reach - 0.5).count();
        let length = end.iter().map(|v| v * v).sum::<f64>().sqrt();
        #[allow(clippy::cast_precision_loss)]
        if length > 0.3 * count as f64 {
            joint.zero = end.map(|v| v / length);
        }
    }
}

/// Reads through `peek`, because spawned vehicles are read outside of the editor's thread.
pub fn beam(peek: &dyn Fn(usize) -> Option<[u8; 4]>, component: usize, definition: usize, live: bool) -> Option<Beam> {
    let int = |address: usize| peek(address).map(i32::from_le_bytes);
    let float = |address: usize| peek(address).map(f32::from_le_bytes).filter(|v| v.is_finite()).map(f64::from);
    let range = float(definition + DEFINITION_RADAR_RANGE)?;
    match int(definition + DEFINITION_TYPE)? {
        TYPE_RADAR => {
            let yaw = float(component + 0x468)?;
            // `m_fov_y` turns around the radar's vertical axis: it is the width.
            let (width, height) = (float(component + 0x41C)?, float(component + 0x418)?);
            let speed = (float(definition + DEFINITION_RADAR_SPEED)? * 60.).to_degrees()
                * float(component + 0x450)?;
            let mode = int(component + 0x45C)?;
            let right = int(component + 0x46C)? & 0xFF != 0;
            // The game's own formula: a narrow beam reaches further.
            let effective = range * 0.02 * 0.02 / (width * height);
            Some(Beam {
                fov: [width * 360., height * 360.],
                widest: false,
                yaw: if live { yaw.to_degrees() } else { 0. },
                pitch: float(component + 0x420)? * 360.,
                sweep: match mode {
                    1 | 2 => Sweep::Full,
                    3 => Sweep::Limited(float(component + 0x438)? * 360.),
                    4 => Sweep::Aimed,
                    _ => Sweep::Fixed,
                },
                turning: match mode {
                    1 => speed,
                    2 => -speed,
                    // Back and forth; in the editor it stands still.
                    3 => if right || !live { speed } else { -speed },
                    _ => 0.,
                },
                interval: int(component + 0x464).filter(|ticks| live && (1..100_000).contains(ticks)),
                range: if effective.is_finite() && effective > 0. { effective } else { range },
            })
        },
        TYPE_LOGIC if int(definition + DEFINITION_LOGIC_TYPE)? == LOGIC_RADAR => {
            // The first radars: width and direction are logic inputs. All but one kind are 90
            // degrees tall.
            let square = int(definition + DEFINITION_LOGIC_SUBTYPE)? == 2;
            let limit = if square { 0.5 } else { 0.125 };
            let width = if live { float(component + 0x694)?.clamp(0.01, limit) } else { limit } * 360.;
            Some(Beam {
                fov: [width, if square { width } else { 90. }],
                widest: !live,
                yaw: if live { float(component + 0x698)?.clamp(-0.5, 0.5) * 360. } else { 0. },
                // The other way around from the later radars.
                pitch: if live { float(component + 0x69C)?.clamp(-0.25, 0.25) * -360. } else { 0. },
                sweep: Sweep::Aimed,
                turning: 0.,
                interval: None,
                range,
            })
        },
        _ => None,
    }
}

/// Whether a radar works right now: not broken, with power, and "Activate" on. The first radars have no such input.
pub fn radar_on(peek: &dyn Fn(usize) -> Option<[u8; 4]>, component: usize, definition: usize, endless: bool) -> Option<bool> {
    /// Ticks without electricity until a block stops.
    const DRY: f64 = 300.;
    let int = |address: usize| peek(address).map(u32::from_le_bytes);
    let first = int(definition + DEFINITION_TYPE)? != TYPE_RADAR.unsigned_abs();
    let electric = component + if first { 0x368 } else { 0x168 };
    let charge = f32::from_le_bytes(peek(electric + 0x1C)?);
    let power = endless || (charge > 0. && f64::from(int(electric + 8)?) < DRY);
    let active = first || int(component + 0x1A8)? & 0xFF != 0;
    Some(power && active && int(component + 8)? == 0)
}

/// Right, up and forward of a radar in body space.
pub fn radar_axes(matrix: Matrix, flags: u8, seeker: bool) -> [[f64; 3]; 3] {
    let sign = mirror(flags).map(f64::from);
    let axis = |i: usize, s: f64| {
        let mut v = [0.; 3];
        v[i] = sign[i] * s;
        rotate(matrix, v)
    };
    if seeker {
        // Built for a nose that points along the block's +Y.
        [axis(0, 1.), axis(2, -1.), axis(1, 1.)]
    } else {
        [axis(0, 1.), axis(1, 1.), axis(2, 1.)]
    }
}

/// The name shown for a component: the player's label, or a microcontroller's own name.
unsafe fn label_of(component: usize, class: &[&str]) -> Option<String> {
    let offset = if class.first() == Some(&MICROCONTROLLER_CLASS) {
        MICROCONTROLLER_NAME
    } else if class.contains(&NAMED_CLASS) {
        COMPONENT_NAME
    } else {
        return None;
    };
    Some(text(component + offset)).filter(|label| !label.is_empty())
}

unsafe fn surfaces(component: usize) -> &'static mut [u32] {
    let data = read::<usize>(component, COMPONENT_SURFACES);
    let count = read::<u32>(component, COMPONENT_SURFACES + 8) as usize;
    if data == 0 || count > 4096 {
        return &mut [];
    }
    std::slice::from_raw_parts_mut(data as *mut u32, count)
}

fn rgb(color: u32) -> Rgb {
    let [r, g, b, _] = color.to_le_bytes();
    [r, g, b]
}

/// Paint slots plus painted surfaces. The additive (glow) color is left alone.
unsafe fn paint(component: usize) -> Vec<*mut u32> {
    let colors = (component + COMPONENT_COLORS) as *mut u32;
    (0..3)
        .map(|i| colors.add(i))
        .chain(surfaces(component).iter_mut().map(std::ptr::from_mut))
        .collect()
}

unsafe fn component_at(bodies: &[usize], point: Point, game: &Native) -> Option<(usize, usize)> {
    bodies.iter().enumerate().find_map(|(index, &body)| {
        let hit = (game.lookup)(body, &point);
        (hit != 0).then(|| (index, read(hit, 0)))
    })
}

unsafe fn read_links(vehicle: usize, bodies: &[usize], game: &Native) -> Vec<Link> {
    let ring: Ring = read(vehicle, VEHICLE_LINKS);
    if !ring.valid() {
        return Vec::new();
    }
    ring.entries(LINK_STRIDE)
        .map(|link| {
            let ends = [0, size_of::<Point>()].map(|offset| {
                let point: Point = read(link, offset);
                (point, component_at(bodies, point, game).unwrap_or((0, 0)))
            });
            Link { ends: ends.map(|(point, (body, _))| (point, body)), owners: ends.map(|(_, (_, owner))| owner), kind: read(link, LINK_KIND) }
        })
        .collect()
}

pub unsafe fn frame(vehicle: usize, game: &Native) -> Frame {
    let bodies = bodies(vehicle);
    let mut index = HashMap::new();
    let mut definitions: Vec<Definition> = Vec::new();
    let mut components = Vec::new();
    let mut palette: HashMap<Rgb, u32> = HashMap::new();
    let (mut mass, mut moment, mut voxels) = (0f64, [0f64; 3], 0u64);
    let (mut min, mut max) = ([f64::MAX; 3], [f64::MIN; 3]);
    let mut class_cache: HashMap<usize, Vec<&str>> = HashMap::new();
    let mut seen = Vec::new();
    let mut flight = flight::Input::default();
    let mut forms = Vec::new(); // where the geometry of each definition is
    let (mut joints, mut radars) = (Vec::new(), Vec::new());
    let mut boxes = vec![Vec::new(); bodies.len()];
    let mut centers = Vec::new();
    let peek = |address: usize| Some(read::<[u8; 4]>(address, 0));

    for (body_index, &body) in bodies.iter().enumerate() {
        let (mut body_mass, mut parts) = (0f64, Vec::new());
        let before = moment;
        for address in ring_pointers(read(body, game.layout.components)) {
            let class = class_cache.entry(read(address, 0)).or_insert_with(|| classes(address));
            let id = *index.entry(definition_of(address)).or_insert_with_key(|&key| {
                definitions.push(define(key, game));
                forms.push(flight.geometry.len());
                flight.geometry.push(geometry(key, class.first().copied().unwrap_or(""), game));
                definitions.len() - 1
            });
            let definition = &mut definitions[id];
            definition.count += 1;
            let own = instance_cells(address, game).map(|cells| shape(cells, game));
            let shape = own.unwrap_or(definition.shape);
            let component_mass = mass_of(definition.mass, own.is_some(), shape.cells);
            voxels += u64::from(shape.cells);

            let position = read::<Point>(address, game.layout.position);
            let matrix = matrix_of(address);
            let origin = position.map(f64::from);
            let center = rotate(matrix, shape.center);
            let corners = [rotate(matrix, shape.min), rotate(matrix, shape.max)];
            let weight = f64::from(component_mass);
            mass += weight;
            for axis in 0..3 {
                moment[axis] += weight * (origin[axis] + center[axis]);
                min[axis] = min[axis].min(origin[axis] + corners[0][axis].min(corners[1][axis]));
                max[axis] = max[axis].max(origin[axis] + corners[0][axis].max(corners[1][axis]));
            }

            seen.clear();
            for color in paint(address) {
                let color = rgb(*color);
                if !seen.contains(&color) {
                    seen.push(color);
                    *palette.entry(color).or_default() += 1;
                }
            }

            body_mass += weight;
            let mut form = forms[id];
            if let Some(own) = instance_surfaces(address, game) {
                // Microcontrollers bring their own surfaces.
                form = flight.geometry.len();
                flight.geometry.push(Geometry {
                    surfaces: faces(own),
                    mirror: [1; 3],
                    fin: None,
                    door: None,
                    fluid: Fluid::None,
                    pipe: false,
                    openings: Vec::new(),
                    open: Vec::new(),
                    plumbing: Plumbing::default(),
                });
            }
            let contents = if matches!(flight.geometry[form].fluid, Fluid::None) {
                (0, 0.)
            } else {
                (read(address, FLUID_TYPE), read(address, FLUID_FILL))
            };
            parts.push(Part { geometry: form, position, matrix, contents });
            joints.extend(joint(definition.address, body_index, position, matrix));
            boxes[body_index].push([
                std::array::from_fn(|i| origin[i] + corners[0][i].min(corners[1][i]) - 0.5),
                std::array::from_fn(|i| origin[i] + corners[0][i].max(corners[1][i]) + 0.5),
            ]);
            if let Some(beam) = beam(&peek, address, definition.address, false) {
                let seeker = read::<i32>(definition.address, DEFINITION_RADAR_TYPE) == 1;
                let flags = read(definition.address, DEFINITION_MIRROR);
                let [right, up, forward] = radar_axes(matrix, flags, seeker);
                radars.push(Radar {
                    address,
                    name: definition.name.clone(),
                    body: body_index,
                    position: origin,
                    right,
                    up,
                    forward,
                    beam,
                    on: true,
                });
            }

            let label = label_of(address, class);
            components.push(Component {
                address,
                definition: id,
                position,
                mass: component_mass,
                label,
            });
        }
        let center = std::array::from_fn(|i| if body_mass > 0. { (moment[i] - before[i]) / body_mass } else { 0. });
        centers.push((body_mass, center));
        flight.bodies.push((body_mass, parts));
    }

    let mut palette: Vec<_> = palette.into_iter().collect();
    palette.sort_unstable_by(|a, b| b.1.cmp(&a.1).then(a.0.cmp(&b.0)));
    #[allow(clippy::cast_possible_truncation)]
    let size = if components.is_empty() {
        [0; 3]
    } else {
        std::array::from_fn(|axis| (max[axis] - min[axis]).round() as i32 + 1)
    };
    let mut joints: Vec<Joint> = joints
        .into_iter()
        .map(|(joint, other)| {
            let turns = component_at(&bodies, other, game)
                .map(|(body, _)| body)
                .filter(|&body| body != joint.body);
            Joint { turns, ..joint }
        })
        .collect();
    let masses: Vec<f64> = flight.bodies.iter().map(|(mass, _)| *mass).collect();
    swing(&mut joints, &masses, &boxes);
    let links = read_links(vehicle, &bodies, game);
    // Ropes use the same kind of link, but the game splits what they join.
    let belt = |&owner: &usize| owner != 0 && read::<i32>(definition_of(owner), DEFINITION_TYPE) == TYPE_BELT;
    flight.belts = links.iter().filter(|link| link.kind == LINK_ROPE && link.owners.iter().all(belt)).map(|link| (link.ends[0].1, link.ends[1].1)).filter(|(a, b)| a != b).collect();

    Frame {
        joints,
        radars,
        flight,
        links,
        bodies: bodies.len(),
        masses: centers,
        components,
        definitions,
        palette,
        voxels,
        mass,
        center_of_mass: moment.map(|v| if mass > 0. { v / mass } else { 0. }),
        size,
    }
}

unsafe fn fields_of(component: usize) -> impl Iterator<Item = &'static Field> {
    let class = classes(component).first().copied();
    FIELDS.iter().filter(move |field| Some(field.class) == class)
}

unsafe fn value_of(component: usize, field: &Field) -> Value {
    let address = component + field.offset;
    match field.kind {
        Kind::F32 => Value::F32(read(address, 0)),
        Kind::I32 => Value::I32(read(address, 0)),
        Kind::Bool => Value::Bool(read::<u8>(address, 0) != 0),
        Kind::Text => Value::Text(text(address)),
        Kind::Property => Value::Property(text(address), read(address, 0x10)),
    }
}

unsafe fn set_value(component: usize, field: &Field, value: &Value) -> Result<(), &'static str> {
    let address = component + field.offset;
    match (field.kind, value) {
        (Kind::F32, Value::F32(value)) => (address as *mut f32).write_unaligned(*value),
        (Kind::Bool, Value::Bool(value)) => (address as *mut u8).write(u8::from(*value)),
        (Kind::Text, Value::Text(value)) => set_text(address, value)?,
        (Kind::Property, Value::Property(label, value)) => {
            set_text(address, label)?;
            ((address + 0x10) as *mut f32).write_unaligned(*value);
        },
        _ => return Err("This field is read-only"),
    }
    Ok(())
}

pub unsafe fn detail(vehicle: usize, component: usize, frame: &Frame, game: &Native) -> Detail {
    let bodies = bodies(vehicle);
    let definition = definition_of(component);
    let class = classes(component);
    let cells = occupied_cells(component, game);
    let occupied: HashSet<Point> = cells.iter().copied().collect();

    let links: Vec<_> = frame
        .links
        .iter()
        .filter_map(|link| {
            let near = link.ends.iter().position(|(point, _)| occupied.contains(point))?;
            let (far, _) = link.ends[1 - near];
            let other = component_at(&bodies, far, game).map_or(0, |(_, other)| other);
            let name = frame.components.iter().find(|c| c.address == other).map_or_else(
                || "?".to_owned(),
                |c| c.label.clone().unwrap_or(frame.definitions[c.definition].name.clone()),
            );
            Some((*link, name))
        })
        .collect();

    let position = read::<Point>(component, game.layout.position);
    let matrix = matrix_of(component);
    let nodes: Ring = read(definition, DEFINITION_NODES);
    let nodes: Vec<usize> = if class.first() == Some(&MICROCONTROLLER_CLASS) {
        ring_pointers(read(component, MICROCONTROLLER_NODES))
    } else if nodes.valid() {
        nodes.entries(NODE_STRIDE).collect()
    } else {
        Vec::new()
    };
    let nodes = nodes
        .into_iter()
        .map(|node| {
            let kind = read(node, 0x34);
            let at = cell(position, matrix, read(node, 0x20));
            Node {
                label: text(node),
                description: text(node + 0x10),
                kind,
                output: read::<u32>(node, 0x30) == 0,
                links: links
                    .iter()
                    .filter(|(link, _)| {
                        link.kind == kind && link.ends.iter().any(|end| Some(end.0) == at)
                    })
                    .count(),
            }
        })
        .collect();

    let known = frame.definitions.iter().find(|d| d.address == definition);
    let own_shape = instance_cells(component, game).is_some();
    let title = label_of(component, &class).filter(|_| class[0] == MICROCONTROLLER_CLASS);
    Detail {
        component,
        #[cfg(feature = "selftest")]
        definition,
        name: title.unwrap_or_else(|| known.map_or_else(String::new, |d| d.name.clone())),
        key: known.map_or_else(String::new, |d| d.key.clone()),
        class: class.first().copied().unwrap_or(""),
        label: class.contains(&NAMED_CLASS).then(|| text(component + COMPONENT_NAME)),
        #[allow(clippy::cast_possible_truncation)]
        mass: mass_of(read(definition, DEFINITION_MASS), own_shape, cells.len() as u32),
        body: bodies
            .iter()
            .position(|&body| body == read(component, game.layout.body))
            .unwrap_or(0),
        same: known.map_or(0, |d| d.count),
        cells,
        colors: read(component, COMPONENT_COLORS),
        nodes,
        fields: fields_of(component).map(|field| (field, value_of(component, field))).collect(),
        xml: (class.first() != Some(&MICROCONTROLLER_CLASS)).then(|| {
            let mut element = xml::save(component);
            element.children.retain(|child| child.name != xml::SLOTS);
            element
        }),
        links,
    }
}

pub fn multiply(a: &Mat4, b: &Mat4) -> Mat4 {
    std::array::from_fn(|i| (0..4).map(|k| a[k * 4 + i % 4] * b[i / 4 * 4 + k]).sum())
}

impl View {
    pub fn camera(&self) -> Mat4 {
        self.camera
    }

    /// World position to normalized device coordinates, the way the game's camera does it.
    /// `None` behind the camera.
    /// Right, up and depth as seen from the camera.
    pub fn from_camera(&self, world: [f64; 3]) -> [f64; 3] {
        let m = &self.camera;
        let relative: [f64; 3] = std::array::from_fn(|i| world[i] - m[12 + i]);
        [0, 4, 8].map(|axis| (0..3).map(|i| relative[i] * m[axis + i]).sum::<f64>())
    }

    /// Distances to the sides of the visible space, a little wider than the window. Positive inside.
    fn inside(&self, [x, y, depth]: [f64; 3], aspect: f64) -> [f64; 5] {
        let (wide, tall) = (depth * 1.2 * aspect / self.focal, depth * 1.2 / self.focal);
        [depth - NEAR, wide - x, wide + x, tall - y, tall + y]
    }

    /// The visible part of a line in camera space.
    pub fn clip_line(&self, a: [f64; 3], b: [f64; 3], aspect: f64) -> Option<[[f64; 3]; 2]> {
        let (from, to) = (self.inside(a, aspect), self.inside(b, aspect));
        let (mut start, mut end) = (0f64, 1f64);
        for (from, to) in from.into_iter().zip(to) {
            if from < 0. && to < 0. {
                return None;
            }
            if from < 0. {
                start = start.max(from / (from - to));
            } else if to < 0. {
                end = end.min(from / (from - to));
            }
        }
        (start < end).then(|| [start, end].map(|t| std::array::from_fn(|i| a[i] + (b[i] - a[i]) * t)))
    }

    /// The visible part of a flat shape in camera space.
    pub fn clip_shape(&self, corners: &[[f64; 3]], aspect: f64) -> Vec<[f64; 3]> {
        let mut shape = corners.to_vec();
        for side in 0..5 {
            let mut kept = Vec::with_capacity(shape.len() + 1);
            for (i, &a) in shape.iter().enumerate() {
                let b = shape[(i + 1) % shape.len()];
                let (from, to) = (self.inside(a, aspect)[side], self.inside(b, aspect)[side]);
                if from >= 0. {
                    kept.push(a);
                }
                if (from >= 0.) != (to >= 0.) {
                    let t = from / (from - to);
                    kept.push(std::array::from_fn(|i| a[i] + (b[i] - a[i]) * t));
                }
            }
            shape = kept;
        }
        shape
    }

    /// Camera space to the window, -1..1 on both axes.
    pub fn flatten(&self, [x, y, depth]: [f64; 3], aspect: f64) -> Option<[f64; 2]> {
        (depth >= NEAR).then(|| [x * self.focal / (aspect * depth), y * self.focal / depth])
    }
}

/// Camera and body matrices. `None` when the camera does not look like one, which keeps the
/// markers off instead of drawing them in the wrong place.
/// The editor's mode while the microcontroller editor is open. The game then hands every step, key and frame to it.
const MODE_MICROCONTROLLER: i32 = 9;

/// Whether the vehicle is out of sight: behind the microcontroller editor, or behind the views to load, save,
/// share or confirm something. Those are the states of the editor's interface in which the game hides its own toolbars.
pub unsafe fn covered(editor: usize, native: &Native) -> bool {
    let mode = read::<i32>(editor, native.layout.mode);
    let interface = read::<usize>(editor, native.layout.ui);
    let state = if interface == 0 { 1 } else { read::<i32>(interface, native.layout.focus) };
    is_covered(mode, state)
}

fn is_covered(mode: i32, state: i32) -> bool {
    mode == MODE_MICROCONTROLLER || matches!(state, 2..=35 | 38 | 40)
}

pub unsafe fn view(editor: usize, vehicle: usize) -> Option<View> {
    let camera = read::<Mat4>(editor + EDITOR_CAMERA, CAMERA_WORLD);
    let fov = read::<f32>(editor + EDITOR_CAMERA, CAMERA_FOV);
    let bodies = bodies(vehicle)
        .into_iter()
        .map(|body| read::<[f32; 16]>(body, BODY_RENDER_TRANSFORM).map(f64::from))
        .collect();
    View::new(camera, fov, read(vehicle, VEHICLE_TRANSFORM), bodies)
}

impl View {
    pub fn new(camera: Mat4, fov: f32, vehicle: Mat4, bodies: Vec<Mat4>) -> Option<Self> {
    let fov = f64::from(fov);
    let dot = |a: usize, b: usize| (0..3).map(|i| camera[a + i] * camera[b + i]).sum::<f64>();
    let unit = [0, 4, 8].iter().all(|&axis| (dot(axis, axis) - 1.).abs() < 0.01);
    let square = [(0, 4), (4, 8), (0, 8)].iter().all(|&(a, b)| dot(a, b).abs() < 0.01);
    if !unit || !square || !(0.1..3.0).contains(&fov) {
        return None;
    }
    Some(Self { camera, focal: 1. / (fov / 2.).tan(), vehicle, bodies })
    }
}

// ---- edits ---------------------------------------------------------------------------------

#[derive(Clone, Debug)]
pub enum Command {
    Select(usize),
    Move(usize, Point),
    /// Quarter turn around a vehicle axis.
    Rotate(usize, usize),
    Rename(usize, String),
    Set { component: usize, field: &'static Field, value: Value, all: bool },
    Paint { component: usize, slot: usize, color: Rgb },
    /// Loads an edited element into the component.
    Xml(usize, Element),
    Recolor { from: Rgb, to: Rgb },
    Undo,
}

/// The state before an edit. Components are revalidated before anything is restored.
pub enum Undo {
    Place { component: usize, definition: usize, position: Point, matrix: Matrix },
    Rename { component: usize, definition: usize, label: String },
    Set(Vec<(usize, usize, &'static Field, Value)>),
    Paint(Vec<(usize, usize, Vec<u32>)>),
    /// Everything the game saves of a component.
    Whole { component: usize, definition: usize, data: Vec<u8> },
}

pub struct Outcome {
    pub message: String,
    pub undo: Option<Undo>,
}

impl Undo {
    pub unsafe fn place(component: usize, position: Point, matrix: Matrix) -> Self {
        Self::Place { component, definition: definition_of(component), position, matrix }
    }
}

/// Every component currently part of the vehicle. Nothing else is ever written to.
unsafe fn installed(vehicle: usize, game: &Native) -> HashSet<usize> {
    bodies(vehicle)
        .into_iter()
        .flat_map(|body| ring_pointers(read(body, game.layout.components)))
        .collect()
}

fn quarter_turn(matrix: Matrix, axis: usize) -> Matrix {
    // (u, v) -> (-v, u) for the two axes perpendicular to `axis`.
    let (u, v) = ((axis + 1) % 3, (axis + 2) % 3);
    let mut result = matrix;
    for row in 0..3 {
        result[row * 3 + u] = -matrix[row * 3 + v];
        result[row * 3 + v] = matrix[row * 3 + u];
    }
    result
}

unsafe fn repaint(component: usize, colors: &[u32]) {
    for (slot, color) in paint(component).into_iter().zip(colors) {
        slot.write_unaligned(*color);
    }
}

unsafe fn paint_state(component: usize) -> (usize, usize, Vec<u32>) {
    let colors = paint(component).into_iter().map(|color| color.read_unaligned()).collect();
    (component, definition_of(component), colors)
}

pub fn plural(count: usize) -> &'static str {
    if count == 1 {
        ""
    } else {
        "s"
    }
}

#[allow(clippy::too_many_lines)]
pub unsafe fn execute(
    editor: usize,
    command: Command,
    game: &Native,
) -> Result<Outcome, &'static str> {
    const GONE: &str = "That component is no longer part of the vehicle";
    let vehicle = read::<usize>(editor, game.layout.vehicle);
    let installed = installed(vehicle, game);
    let done = |message: String, undo| Ok(Outcome { message, undo: Some(undo) });

    match command {
        Command::Select(component) => {
            if !installed.contains(&component) {
                return Err(GONE);
            }
            super::transform_capture::select(editor, component, game);
            Ok(Outcome { message: String::new(), undo: None })
        },
        Command::Move(component, _) | Command::Rotate(component, _) => {
            if !installed.contains(&component) {
                return Err(GONE);
            }
            let position = read::<Point>(component, game.layout.position);
            let matrix = matrix_of(component);
            let (target, rotation, message) = match command {
                Command::Move(_, by) => {
                    (std::array::from_fn(|i| position[i].saturating_add(by[i])), matrix, "Moved")
                },
                Command::Rotate(_, axis) => (position, quarter_turn(matrix, axis), "Rotated"),
                _ => unreachable!(),
            };
            relocate(editor, component, target, rotation, game)?;
            super::transform_capture::select(editor, component, game);
            done(message.to_owned(), Undo::place(component, position, matrix))
        },
        Command::Rename(component, label) => {
            if !installed.contains(&component) {
                return Err(GONE);
            }
            if !classes(component).contains(&NAMED_CLASS) {
                return Err("This component cannot have a custom name");
            }
            let previous = text(component + COMPONENT_NAME);
            set_text(component + COMPONENT_NAME, &label)?;
            let definition = definition_of(component);
            done("Renamed".to_owned(), Undo::Rename { component, definition, label: previous })
        },
        Command::Set { component, field, value, all } => {
            if !installed.contains(&component) {
                return Err(GONE);
            }
            if classes(component).first() != Some(&field.class) {
                return Err("That field belongs to another component type");
            }
            if matches!(value, Value::F32(v) | Value::Property(_, v) if !v.is_finite()) {
                return Err("Enter a normal number");
            }
            let definition = definition_of(component);
            let targets: Vec<_> = if all {
                installed.into_iter().filter(|&c| definition_of(c) == definition).collect()
            } else {
                vec![component]
            };
            let mut undo = Vec::with_capacity(targets.len());
            for &target in &targets {
                undo.push((target, definition, field, value_of(target, field)));
                set_value(target, field, &value)?;
            }
            let count = targets.len();
            done(
                format!("Set {} on {count} component{}", field.name, plural(count)),
                Undo::Set(undo),
            )
        },
        Command::Paint { component, slot, color } => {
            if !installed.contains(&component) || slot >= 3 {
                return Err(GONE);
            }
            let undo = Undo::Paint(vec![paint_state(component)]);
            let target = (component + COMPONENT_COLORS + slot * 4) as *mut Rgb;
            // Painted surfaces that still show the old base color follow it.
            let previous = target.read();
            target.write(color);
            for surface in surfaces(component) {
                if slot == 0 && rgb(*surface) == previous {
                    std::ptr::from_mut(surface).cast::<Rgb>().write(color);
                }
            }
            rebuild_mesh(editor, game);
            done("Painted".to_owned(), undo)
        },
        Command::Recolor { from, to } => {
            let mut undo = Vec::new();
            for component in installed {
                let slots = paint(component);
                if !slots.iter().any(|&slot| rgb(slot.read_unaligned()) == from) {
                    continue;
                }
                undo.push(paint_state(component));
                for slot in slots {
                    if rgb(slot.read_unaligned()) == from {
                        slot.cast::<Rgb>().write(to); // keeps the 4th byte
                    }
                }
            }
            if undo.is_empty() {
                return Err("Nothing uses that color");
            }
            rebuild_mesh(editor, game);
            let count = undo.len();
            done(format!("Recolored {count} component{}", plural(count)), Undo::Paint(undo))
        },
        Command::Xml(component, wanted) => {
            if !installed.contains(&component) {
                return Err(GONE);
            }
            if classes(component).first() == Some(&MICROCONTROLLER_CLASS) {
                return Err("Edit microcontrollers in the game's own editor");
            }
            let current = xml::save(component);
            let wanted = xml::prepare(wanted, &current)?;
            let data = xml::snapshot(component).ok_or("This block holds too much data")?;
            let undo = Undo::Whole { component, definition: definition_of(component), data };
            let colors = paint_state(component);
            let before: Vec<_> =
                fields_of(component).map(|field| (field, value_of(component, field))).collect();
            xml::load(component, &wanted);
            // Numbers lose digits on their way through the text. Put back what was not edited.
            for (field, value) in before {
                if wanted.attribute(field.name) == current.attribute(field.name)
                    && wanted.child(field.name) == current.child(field.name)
                {
                    let _ = set_value(component, field, &value);
                }
            }
            if paint_state(component) != colors {
                rebuild_mesh(editor, game);
            }
            let mut ignored = Vec::new();
            xml::left_out(&wanted, Some(&xml::save(component)), &mut ignored);
            let mut message = "Applied".to_owned();
            if !ignored.is_empty() {
                message = format!("Applied. At its default, or unknown to the game: {}", ignored.join(", "));
            }
            done(message, undo)
        },
        Command::Undo => Err("Nothing to undo"),
    }
}

/// Restores a previous state. Components deleted since then are skipped.
pub unsafe fn restore(editor: usize, undo: Undo, game: &Native) -> Result<String, &'static str> {
    const GONE: &str = "Cannot undo: the component was deleted";
    let installed = installed(read(editor, game.layout.vehicle), game);
    let alive = |component: usize, definition: usize| {
        installed.contains(&component) && definition_of(component) == definition
    };
    match undo {
        Undo::Place { component, definition, position, matrix } => {
            if !alive(component, definition) {
                return Err(GONE);
            }
            relocate(editor, component, position, matrix, game)?;
            super::transform_capture::select(editor, component, game);
        },
        Undo::Rename { component, definition, label } => {
            if !alive(component, definition) {
                return Err(GONE);
            }
            set_text(component + COMPONENT_NAME, &label)?;
        },
        Undo::Set(values) => {
            for (component, definition, field, value) in values {
                if alive(component, definition) {
                    set_value(component, field, &value)?;
                }
            }
        },
        Undo::Whole { component, definition, data } => {
            if !alive(component, definition) {
                return Err(GONE);
            }
            let colors = paint_state(component);
            xml::restore(component, &data);
            if paint_state(component) != colors {
                rebuild_mesh(editor, game);
            }
        },
        Undo::Paint(states) => {
            for (component, definition, colors) in states {
                if alive(component, definition) {
                    repaint(component, &colors);
                }
            }
            rebuild_mesh(editor, game);
        },
    }
    Ok("Undone".to_owned())
}

#[cfg(test)]
mod tests {
    use super::is_covered;

    #[test]
    fn nothing_is_drawn_over_other_screens() {
        // Building, with any tool, and the interface switched off.
        assert!((0..9).all(|mode| !is_covered(mode, 1) && !is_covered(mode, 0)));
        // The microcontroller editor, whatever the vehicle's own interface was doing before.
        assert!((0..=40).all(|state| is_covered(9, state)));
        // Load, save, share, loading, thumbnail.
        assert!([2, 3, 8, 11, 12, 19, 22, 40].iter().all(|&state| is_covered(0, state)));
    }
}
