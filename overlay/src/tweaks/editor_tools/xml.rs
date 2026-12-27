//! A component as the text the game would save it as, and back. The game's own save and load code
//! does the work, so every property of every block is covered, also those the inspector has no
//! field for. Only the XML library in between (rapidxml) is reproduced here.

use std::fmt::Write as _;

use super::transform_capture::read;

const SERIALIZE_SLOT: usize = 0x260;
/// Which save format a component is read as. The newest is the one that gets written.
const COMPONENT_FORMAT: usize = 0x10;
const NEWEST_FORMAT: i32 = 3;
/// Only what a player builds, no simulation state.
const DESIGN: u64 = 1;
/// Logic, fluid, torque, electric, rope and steam nodes: pointer, capacity, start, count.
pub const NODE_LISTS: [usize; 6] = [0xB8, 0xD0, 0xE8, 0x100, 0x118, 0x130];

type SerializeFn = unsafe extern "system" fn(usize, *mut [u64; 8], *mut Archive, *mut Node);

#[repr(C)]
struct Archive {
    unknown: [u64; 2],
    stream: *mut Stream,
    file: *mut File,
    /// 0 is XML, 1 is binary.
    binary: i32,
    writing: u8,
}

#[repr(C)]
struct Stream {
    unknown: u64,
    at: *mut u8,
    left: u32,
    writing: u8,
}

/// The XML document with its memory pool.
#[repr(C)]
struct File {
    unknown: [u64; 12],
    begin: *mut u8,
    at: *mut u8,
    end: *mut u8,
    unused: [u64; 0x80],
    alloc: usize,
    free: usize,
    padding: [u64; 2],
    writing: u8,
    more: [u64; 32],
}

/// Name, value and parent come first in nodes and attributes alike.
#[repr(C)]
struct Base {
    name: *const u8,
    value: *const u8,
    name_size: usize,
    value_size: usize,
    parent: *mut Node,
}

#[repr(C)]
struct Node {
    base: Base,
    kind: u64,
    first_node: *mut Node,
    last_node: *mut Node,
    first_attribute: *mut Attribute,
    last_attribute: *mut Attribute,
    previous: *mut Node,
    next: *mut Node,
}

#[repr(C)]
struct Attribute {
    base: Base,
    previous: *mut Attribute,
    next: *mut Attribute,
}

const _: () = assert!(std::mem::offset_of!(File, begin) == 0x60);
const _: () = assert!(std::mem::offset_of!(File, alloc) == 0x60 + 0x83 * 8);
const _: () = assert!(std::mem::offset_of!(File, writing) == 0x498);
const _: () = assert!(std::mem::size_of::<Node>() == 0x60);

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Element {
    pub name: String,
    pub attributes: Vec<(String, String)>,
    pub children: Vec<Element>,
}

impl Element {
    pub fn attribute(&self, name: &str) -> Option<&str> {
        self.attributes.iter().find(|(key, _)| key == name).map(|(_, value)| value.as_str())
    }

    pub fn child(&self, name: &str) -> Option<&Self> {
        self.children.iter().find(|child| child.name == name)
    }

    /// Attributes on lines of their own, so that they can be read and edited.
    pub fn print(&self) -> String {
        let mut text = String::new();
        self.print_to(&mut text, 0);
        text
    }

    fn print_to(&self, text: &mut String, depth: usize) {
        let pad = "  ".repeat(depth);
        let _ = write!(text, "{pad}<{}", self.name);
        let long = self.attributes.len() > 4;
        for (name, value) in &self.attributes {
            if long {
                let _ = write!(text, "\n{pad}  ");
            } else {
                text.push(' ');
            }
            let _ = write!(text, "{name}=\"");
            for c in value.chars() {
                match c {
                    '&' => text.push_str("&amp;"),
                    '<' => text.push_str("&lt;"),
                    '>' => text.push_str("&gt;"),
                    '"' => text.push_str("&quot;"),
                    '\n' => text.push_str("&#10;"),
                    '\r' => text.push_str("&#13;"),
                    '\t' => text.push_str("&#9;"),
                    c => text.push(c),
                }
            }
            text.push('"');
        }
        if self.children.is_empty() {
            text.push_str("/>");
        } else if self.children.iter().all(|c| c.attributes.is_empty() && c.children.is_empty()) {
            text.push('>');
            for child in &self.children {
                let _ = write!(text, "<{}/>", child.name);
            }
            let _ = write!(text, "</{}>", self.name);
        } else {
            text.push('>');
            for child in &self.children {
                text.push('\n');
                child.print_to(text, depth + 1);
            }
            let _ = write!(text, "\n{pad}</{}>", self.name);
        }
    }

    pub fn parse(text: &str) -> Result<Self, String> {
        let mut parser = Parser { text, at: 0 };
        let element = parser.element(0)?;
        parser.space();
        if parser.at == text.len() { Ok(element) } else { Err(parser.error("text after the end")) }
    }
}

struct Parser<'a> {
    text: &'a str,
    at: usize,
}

impl<'a> Parser<'a> {
    fn rest(&self) -> &'a str {
        &self.text[self.at..]
    }

    fn error(&self, what: &str) -> String {
        format!("Line {}: {what}", self.text[..self.at].matches('\n').count() + 1)
    }

    fn space(&mut self) {
        self.at += self.rest().len() - self.rest().trim_start().len();
    }

    fn take(&mut self, wanted: &str) -> bool {
        let found = self.rest().starts_with(wanted);
        if found {
            self.at += wanted.len();
        }
        found
    }

    fn name(&mut self) -> Result<String, String> {
        let rest = self.rest();
        let end = rest
            .find(|c: char| !(c.is_ascii_alphanumeric() || "_-.:".contains(c)))
            .unwrap_or(rest.len());
        if end == 0 {
            return Err(self.error("a name is missing"));
        }
        self.at += end;
        Ok(rest[..end].to_owned())
    }

    fn element(&mut self, depth: usize) -> Result<Element, String> {
        self.space();
        if depth > 32 {
            return Err(self.error("too many levels"));
        }
        if !self.take("<") {
            return Err(self.error("expected <"));
        }
        let mut element = Element { name: self.name()?, ..Element::default() };
        loop {
            self.space();
            if self.take("/>") {
                return Ok(element);
            }
            if self.take(">") {
                break;
            }
            let name = self.name()?;
            self.space();
            if !self.take("=") {
                return Err(self.error(&format!("{name} has no =")));
            }
            self.space();
            if !self.take("\"") {
                return Err(self.error(&format!("the value of {name} needs quotes")));
            }
            let Some(end) = self.rest().find('"') else {
                return Err(self.error(&format!("the value of {name} has no closing quote")));
            };
            let value = decode(&self.rest()[..end]).ok_or_else(|| self.error("bad & code"))?;
            if value.contains('\0') {
                return Err(self.error("bad & code"));
            }
            self.at += end + 1;
            if element.attribute(&name).is_some() {
                return Err(self.error(&format!("{name} is there twice")));
            }
            element.attributes.push((name, value));
        }
        loop {
            self.space();
            if self.take("</") {
                if self.name()? != element.name {
                    return Err(self.error(&format!("<{}> is not closed", element.name)));
                }
                self.space();
                return if self.take(">") { Ok(element) } else { Err(self.error("expected >")) };
            }
            element.children.push(self.element(depth + 1)?);
        }
    }
}

fn decode(text: &str) -> Option<String> {
    let mut result = String::with_capacity(text.len());
    let mut rest = text;
    while let Some(at) = rest.find('&') {
        result.push_str(&rest[..at]);
        let end = at + rest[at..].find(';')?;
        result.push(match &rest[at + 1..end] {
            "amp" => '&',
            "lt" => '<',
            "gt" => '>',
            "quot" => '"',
            "apos" => '\'',
            code => {
                let code = code.strip_prefix('#')?;
                let number = match code.strip_prefix('x') {
                    Some(hex) => u32::from_str_radix(hex, 16).ok()?,
                    None => code.parse().ok()?,
                };
                char::from_u32(number)?
            },
        });
        rest = &rest[end + 1..];
    }
    result.push_str(rest);
    Some(result)
}

unsafe fn serialize(component: usize, archive: &mut Archive, node: *mut Node) {
    let function: SerializeFn =
        std::mem::transmute(read::<usize>(read::<usize>(component, 0), SERIALIZE_SLOT));
    // The assets come first; only the vehicle loader itself looks at them.
    let mut context = [0, 0, DESIGN, 0, 0, 0, 0, 0];
    if archive.writing != 0 {
        function(component, &mut context, archive, node);
        return;
    }
    let format = (component + COMPONENT_FORMAT) as *mut i32;
    let previous = format.read();
    format.write(NEWEST_FORMAT);
    // Loading registers the block's own nodes in these lists, and only some are emptied before.
    // The nodes are part of the block, so the old entries are still right.
    let lists: &[usize] = if has_nodes(component) { &NODE_LISTS } else { &[] };
    let counts: Vec<_> = lists
        .iter()
        .map(|list| ((component + list + 0x10) as *mut u32, read::<u32>(component, list + 0x10)))
        .collect();
    function(component, &mut context, archive, node);
    for (count, before) in counts {
        if before > 0 && count.read() > before {
            count.write(before);
        }
    }
    format.write(previous);
}

/// Plain blocks and pipes are smaller and end before the node lists.
pub unsafe fn has_nodes(component: usize) -> bool {
    super::game::classes(component).contains(&super::game::NODES_CLASS)
}

unsafe fn string(data: *const u8, size: usize) -> String {
    if data.is_null() {
        return String::new();
    }
    let size = if size == 0 { (0..1 << 20).take_while(|&i| *data.add(i) != 0).count() } else { size };
    String::from_utf8_lossy(std::slice::from_raw_parts(data, size)).into_owned()
}

unsafe fn from_native(node: *const Node, depth: usize) -> Element {
    let base = &(*node).base;
    let mut element = Element { name: string(base.name, base.name_size), ..Element::default() };
    let mut attribute = (*node).first_attribute;
    while !attribute.is_null() {
        let base = &(*attribute).base;
        element
            .attributes
            .push((string(base.name, base.name_size), string(base.value, base.value_size)));
        attribute = (*attribute).next;
    }
    let mut child = (*node).first_node;
    while !child.is_null() && depth < 32 {
        // Plain text between tags has no name.
        if !(*child).base.name.is_null() {
            element.children.push(from_native(child, depth + 1));
        }
        child = (*child).next;
    }
    element
}

/// The component the way it would be saved.
pub unsafe fn save(component: usize) -> Element {
    const ROOM: usize = 1 << 20;
    let mut pool = vec![0u64; ROOM / 8];
    let mut file: Box<File> = Box::new(std::mem::zeroed());
    file.begin = pool.as_mut_ptr().cast();
    file.at = file.begin;
    file.end = file.begin.add(ROOM);
    file.writing = 1;
    let mut archive = Archive {
        unknown: [0; 2],
        stream: std::ptr::null_mut(),
        file: &mut *file,
        binary: 0,
        writing: 1,
    };
    let mut root: Node = std::mem::zeroed();
    root.base.name = c"o".as_ptr().cast();
    root.base.name_size = 1;
    root.kind = 1;
    serialize(component, &mut archive, &mut root);
    from_native(&root, 0)
}

/// Owns everything a loaded document points to.
#[derive(Default)]
struct Document {
    strings: Vec<Vec<u8>>,
    nodes: Vec<Box<Node>>,
    attributes: Vec<Box<Attribute>>,
}

impl Document {
    fn text(&mut self, text: &str) -> (*const u8, usize) {
        let mut bytes = text.as_bytes().to_vec();
        bytes.push(0);
        let data = bytes.as_ptr();
        self.strings.push(bytes);
        (data, text.len())
    }

    unsafe fn build(&mut self, element: &Element, parent: *mut Node) -> *mut Node {
        let mut node: Box<Node> = Box::new(std::mem::zeroed());
        let at: *mut Node = &mut *node;
        self.nodes.push(node);
        ((*at).base.name, (*at).base.name_size) = self.text(&element.name);
        (*at).base.parent = parent;
        (*at).kind = 1;
        for (name, value) in &element.attributes {
            let mut attribute: Box<Attribute> = Box::new(std::mem::zeroed());
            let here: *mut Attribute = &mut *attribute;
            self.attributes.push(attribute);
            ((*here).base.name, (*here).base.name_size) = self.text(name);
            ((*here).base.value, (*here).base.value_size) = self.text(value);
            (*here).base.parent = at;
            (*here).previous = (*at).last_attribute;
            if (*at).last_attribute.is_null() {
                (*at).first_attribute = here;
            } else {
                (*(*at).last_attribute).next = here;
            }
            (*at).last_attribute = here;
        }
        for child in &element.children {
            let here = self.build(child, at);
            (*here).previous = (*at).last_node;
            if (*at).last_node.is_null() {
                (*at).first_node = here;
            } else {
                (*(*at).last_node).next = here;
            }
            (*at).last_node = here;
        }
        at
    }
}

/// Loads the element into an existing component, the way the game does for a new one.
pub unsafe fn load(component: usize, element: &Element) {
    let mut document = Document::default();
    // The loaders look for siblings through the parent, so there has to be one.
    let mut parent: Node = std::mem::zeroed();
    let root = document.build(element, &mut parent);
    parent.first_node = root;
    parent.last_node = root;
    let mut file: Box<File> = Box::new(std::mem::zeroed());
    let mut archive = Archive {
        unknown: [0; 2],
        stream: std::ptr::null_mut(),
        file: &mut *file,
        binary: 0,
        writing: 0,
    };
    serialize(component, &mut archive, root);
}

/// The same data in the game's binary form, which keeps every digit. `None` if it does not fit.
pub unsafe fn snapshot(component: usize) -> Option<Vec<u8>> {
    const ROOM: usize = 1 << 20;
    let mut data = vec![0u8; ROOM];
    let left = binary(component, &mut data, 1);
    if left < 4096 {
        return None;
    }
    data.truncate(ROOM - left);
    Some(data)
}

pub unsafe fn restore(component: usize, snapshot: &[u8]) {
    binary(component, &mut snapshot.to_vec(), 0);
}

unsafe fn binary(component: usize, data: &mut [u8], writing: u8) -> usize {
    #[allow(clippy::cast_possible_truncation)]
    let mut stream =
        Stream { unknown: data.as_mut_ptr() as u64, at: data.as_mut_ptr(), left: data.len() as u32, writing };
    let mut file: Box<File> = Box::new(std::mem::zeroed());
    let mut archive =
        Archive { unknown: [0; 2], stream: &mut stream, file: &mut *file, binary: 1, writing };
    let mut node: Node = std::mem::zeroed();
    serialize(component, &mut archive, &mut node);
    stream.left as usize
}

/// A name in `wanted` that did not make it into `saved`: unknown to the game or at its default.
pub fn left_out(wanted: &Element, saved: Option<&Element>, result: &mut Vec<String>) {
    for (name, _) in &wanted.attributes {
        if saved.map_or(true, |saved| saved.attribute(name).is_none()) && !result.contains(name) {
            result.push(name.clone());
        }
    }
    for child in &wanted.children {
        if child.name != SLOTS {
            left_out(child, saved.and_then(|saved| saved.child(&child.name)), result);
        }
    }
}

/// Names each class looks for besides the common ones, from its save code. The game leaves
/// properties at their default out of the file, so without this nobody would know they exist.
#[rustfmt::skip]
const NAMES: &[(&str, &[&str])] = &[
    ("c_scene_vehicle_component_button", &["default_state", "hold_duration", "max_lever_value", "min_lever_value", "sensitivity", "starting_lever_value", "val_1_name", "val_2_name"]),
    ("c_scene_vehicle_component_camera", &["ir_laser"]),
    ("c_scene_vehicle_component_composite", &["color_mode", "display_1", "display_2", "display_3", "display_4", "input_ch_1", "input_ch_2", "input_ch_3"]),
    ("c_scene_vehicle_component_connector", &["ordinance_type"]),
    ("c_scene_vehicle_component_data_logger", &["threshold"]),
    ("c_scene_vehicle_component_door_manual", &["is_open"]),
    ("c_scene_vehicle_component_door_manual_sliding", &["is_open"]),
    ("c_scene_vehicle_component_electric", &["default_state", "spawn_charge"]),
    ("c_scene_vehicle_component_engine", &["max_force_scale", "rps_limit"]),
    ("c_scene_vehicle_component_friction_block", &["grip_factor"]),
    ("c_scene_vehicle_component_gyro", &["throttle_max", "throttle_min"]),
    ("c_scene_vehicle_component_indicator", &["decimal_point_pos", "is_infrared", "max_value", "min_value", "pitch", "volume", "warning1"]),
    ("c_scene_vehicle_component_light", &["ir"]),
    ("c_scene_vehicle_component_logic_gate", &["exp", "func_type", "impact_sensor_threshold", "is_infrared", "is_inverted", "lss_mode", "max_lever_value", "max_threshold", "min_lever_value", "min_threshold", "pid_controller_kd", "pid_controller_ki", "pid_controller_kp", "pid_controller_max_error", "pressure_sensor_resistance", "property_output_float_val", "property_text", "radar_fov", "sensitivity", "sensor_mode", "sensor_radius", "sensor_type", "starting_lever_value", "timer_scalar_1", "timer_scalar_2"]),
    ("c_scene_vehicle_component_multibody", &["gear_ratio", "max_force_scalar"]),
    ("c_scene_vehicle_component_nuclear", &["fuel_spawn"]),
    ("c_scene_vehicle_component_oil_rig", &["spawn_rod"]),
    ("c_scene_vehicle_component_parachute", &["scale"]),
    ("c_scene_vehicle_component_pump", &["max_force_scale"]),
    ("c_scene_vehicle_component_radar", &["is_infrared", "m_fov_x", "m_fov_y", "m_range_factor", "m_sweep_limit", "m_sweep_mode", "m_sweep_speed"]),
    ("c_scene_vehicle_component_rudder", &["keel_force_factor"]),
    ("c_scene_vehicle_component_seat", &["ai_type", "axis_sensitivity", "trim_w_display", "trim_x_display", "trim_y_display", "trim_z_display"]),
    ("c_scene_vehicle_component_sign", &["ca", "cc", "gc", "gca"]),
    ("c_scene_vehicle_component_ski", &["spring_factor"]),
    ("c_scene_vehicle_component_water", &["fluid_fill", "fluid_type"]),
    ("c_scene_vehicle_component_weapon", &["ammo_loaded", "ammo_type", "destroy_vehicles", "impact_sensor_threshold", "property_ammo_damage", "property_ammo_type"]),
    ("c_scene_vehicle_component_wheel", &["grip_factor"]),
    ("c_scene_vehicle_component_wheel_advanced", &["damping_factor", "double_wheel", "grip_factor", "stiffness_factor", "tire_type", "tyre_pressure", "wheel_size"]),
    ("c_scene_vehicle_component_winch", &["gear_ratio", "max_force_scalar"]),
];

/// Properties of this class that `element` does not show, because they are at their default.
pub fn hidden(class: &str, element: &Element) -> Vec<&'static str> {
    let own = NAMES.iter().find(|(name, _)| *name == class).map_or(&[][..], |(_, names)| *names);
    own.iter()
        .chain(&["bc", "bc2", "bc3", "ac"])
        .copied()
        .filter(|name| element.attribute(name).is_none() && element.child(name).is_none())
        .collect()
}

/// Checks an edited element against the component's current one and fills in what the editor
/// does not show.
pub fn prepare(mut wanted: Element, current: &Element) -> Result<Element, &'static str> {
    const PLACE: &str = "r and vp place the block. Change them with Move and rotate";
    let place = |element: &Element| {
        let vp = element.child("vp").cloned().unwrap_or_default();
        let axis = |name| vp.attribute(name).map_or(Some(0), |v| v.trim().parse::<i32>().ok());
        (element.attribute("r").map(str::to_owned), ["x", "y", "z"].map(axis))
    };
    if wanted.name != current.name {
        return Err("The outer element has to stay <o>");
    }
    if place(&wanted) != place(current) {
        return Err(PLACE);
    }
    let count = |element: &Element| {
        element.attribute("sc").and_then(|sc| sc.split(',').next()).map(str::to_owned)
    };
    if count(&wanted) != count(current) {
        return Err("The first number of sc is the number of surfaces, it has to stay");
    }
    fn endless(element: &Element) -> bool {
        element.attributes.iter().any(|(_, v)| v.trim().parse::<f64>().is_ok_and(|v| !v.is_finite()))
            || element.children.iter().any(endless)
    }
    if endless(&wanted) {
        return Err("Enter a normal number");
    }
    for child in &mut wanted.children {
        // <name text="0.5" value="0.5"/>: the text is what the player sees, the value what counts.
        let before = current.child(&child.name);
        let old = |key| before.and_then(|before| before.attribute(key));
        let Some(text) = child.attribute("text").map(str::to_owned) else { continue };
        if Some(text.as_str()) != old("text") && child.attribute("value") == old("value") {
            if let Ok(number) = text.trim().parse::<f32>() {
                child.attributes.retain(|(name, _)| name != "value");
                child.attributes.push(("value".to_owned(), number.to_string()));
            }
        }
    }
    if wanted.child(SLOTS).is_none() {
        wanted.children.extend(current.child(SLOTS).cloned());
    }
    Ok(wanted)
}

/// The values on the logic nodes. They change all the time and are not properties.
pub const SLOTS: &str = "logic_slots";
