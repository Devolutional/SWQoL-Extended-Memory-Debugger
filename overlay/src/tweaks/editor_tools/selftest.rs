//! Runs the Editor Tools against a real vehicle: injected into server64.exe, a blank object with
//! the editor's layout points at a spawned vehicle, and the server's own thread drives the tick.
//!
//! `selftest.txt` next to the DLL's working directory holds the vehicle's address (hex).
//! Results are written to `selftest.log`; afterwards a window shows the overlay live.

use std::{
    collections::{HashMap, HashSet},
    fmt::Write as _,
    sync::atomic::{AtomicUsize, Ordering},
    sync::Mutex,
};

use memory_rs::internal::process_info::ProcessInfo;
use retour::GenericDetour;
use winapi::um::libloaderapi::{GetModuleHandleA, GetProcAddress};
use winapi::um::processthreadsapi::GetCurrentThreadId;

use super::fields::Kind;
use super::game::{self, Command, Mat4, Value, VOXEL};
use super::transform_capture::{self, cell, occupied_cells, read, Native, Point, Ring};

type SleepFn = extern "system" fn(u32);
static mut SLEEP: Option<GenericDetour<SleepFn>> = None;
static THREAD: AtomicUsize = AtomicUsize::new(0);
static EDITOR: AtomicUsize = AtomicUsize::new(0);
static VEHICLE: AtomicUsize = AtomicUsize::new(0);
static STEP: AtomicUsize = AtomicUsize::new(0);
/// Cubes and camera for the window: center, color; projection, view.
static SCENE: Mutex<(Vec<([f32; 3], [u8; 3])>, Mat4, Mat4)> =
    Mutex::new((Vec::new(), [0.; 16], [0.; 16]));

pub fn run() -> bool {
    let Ok(process) = ProcessInfo::new(Some("server64.exe")) else {
        return false;
    };
    let base = process.region.start_address;
    let address = std::fs::read_to_string("selftest.txt").unwrap_or_default();
    let vehicle = usize::from_str_radix(address.trim(), 16).unwrap_or(0);
    unsafe {
        if let Err(error) = game::init(&process.region)
            .and_then(|()| transform_capture::server_bindings(base).map(|_| ()))
        {
            log(&format!("FAIL setup: {error:#}\n"));
            return true;
        }
        let editor = Box::leak(vec![0u64; 0xA000 / 8].into_boxed_slice()).as_mut_ptr() as usize;
        let flag = Box::leak(Box::new(0u8)) as *mut u8 as usize;
        ((editor + 0x1400) as *mut usize).write(vehicle);
        ((editor + 0x8) as *mut usize).write(flag);
        ((editor + 0xE70) as *mut usize).write(flag);
        EDITOR.store(editor, Ordering::Release);
        VEHICLE.store(vehicle, Ordering::Release);

        THREAD.store(first_thread(), Ordering::Release);
        let kernel = GetModuleHandleA(c"kernel32.dll".as_ptr());
        let sleep = GetProcAddress(kernel, c"Sleep".as_ptr());
        let sleep = std::mem::transmute::<_, SleepFn>(sleep);
        match GenericDetour::new(sleep, sleep_hook) {
            Ok(detour) => {
                SLEEP = Some(detour);
                #[allow(static_mut_refs)]
                if let Err(e) = SLEEP.as_ref().unwrap().enable() {
                    log(&format!("FAIL detour: {e}\n"));
                }
            },
            Err(e) => log(&format!("FAIL detour: {e}\n")),
        }
    }
    std::thread::spawn(move || unsafe { window::run() });
    std::thread::sleep(std::time::Duration::from_secs(2));
    crate::overlay_for_selftest(&process.region);
    true
}

unsafe fn first_thread() -> usize {
    #[repr(C)]
    struct Entry {
        size: u32,
        usage: u32,
        thread: u32,
        process: u32,
        base: i32,
        delta: i32,
        flags: u32,
    }
    extern "system" {
        fn CreateToolhelp32Snapshot(flags: u32, process: u32) -> isize;
        fn Thread32First(snapshot: isize, entry: *mut Entry) -> i32;
        fn Thread32Next(snapshot: isize, entry: *mut Entry) -> i32;
        fn CloseHandle(handle: isize) -> i32;
        fn GetCurrentProcessId() -> u32;
    }
    let snapshot = CreateToolhelp32Snapshot(4, 0);
    let mut entry = Entry { size: 28, usage: 0, thread: 0, process: 0, base: 0, delta: 0, flags: 0 };
    let mut more = Thread32First(snapshot, &mut entry) != 0;
    while more && entry.process != GetCurrentProcessId() {
        more = Thread32Next(snapshot, &mut entry) != 0;
    }
    CloseHandle(snapshot);
    if more { entry.thread as usize } else { 0 }
}

fn log(text: &str) {
    use std::io::Write;
    if let Ok(mut file) =
        std::fs::OpenOptions::new().create(true).append(true).open("selftest.log")
    {
        let _ = file.write_all(text.as_bytes());
    }
}

extern "system" fn sleep_hook(ms: u32) {
    unsafe {
        #[allow(static_mut_refs)]
        SLEEP.as_ref().unwrap().call(ms);
        let me = GetCurrentThreadId() as usize;
        // The server loop is the process' first thread. Others also sleep, while vehicles move.
        if ms <= 20 && THREAD.load(Ordering::Acquire) == me {
            tick();
        }
    }
}

unsafe fn tick() {
    let editor = EDITOR.load(Ordering::Acquire);
    let vehicle = VEHICLE.load(Ordering::Acquire);
    let Ok(native) = transform_capture::server_bindings(0) else { return };
    match STEP.fetch_add(1, Ordering::AcqRel) {
        0 if std::path::Path::new("selftest_quick.txt").exists() => {},
        0 => {
            let mut report = String::new();
            tests(editor, vehicle, native, &mut report);
            log(&report);
        },
        _ => {
            camera(editor, vehicle, native);
            // `selftest_mode.txt` picks what the window shows: the editor, its microcontroller editor, or the spawned vehicle.
            let shown = std::fs::read_to_string("selftest_mode.txt").unwrap_or_default();
            *((editor + native.layout.mode) as *mut i32) = if shown.trim() == "microcontroller" { 9 } else { 0 };
            if shown.trim() != "world" {
                super::on_editor_tick(editor, native);
            }
        },
    }
}

/// The client's code, loaded next to the server but never run. `selftest_client.txt` holds its path.
pub fn client() -> Option<memory_rs::internal::memory_region::MemoryRegion> {
    let path = std::fs::read_to_string("selftest_client.txt").ok()?;
    let path: Vec<u16> = path.trim().encode_utf16().chain([0]).collect();
    let base = unsafe { winapi::um::libloaderapi::LoadLibraryExW(path.as_ptr(), std::ptr::null_mut(), 1) } as usize;
    if base == 0 {
        log("client not loaded\n");
        return None;
    }
    let size = unsafe {
        let pe = base + (*((base + 0x3C) as *const u32)) as usize;
        *((pe + 0x50) as *const u32) as usize
    };
    memory_rs::internal::memory_region::MemoryRegion::new(base, size, false).ok()
}

/// Vehicle list, camera and field of view for the drawings in the world.
pub fn world_view() -> Option<(usize, Mat4, f32)> {
    let list = std::fs::read_to_string("selftest_world.txt").ok()?;
    let editor = EDITOR.load(Ordering::Acquire);
    Some((usize::from_str_radix(list.trim(), 16).ok()?, unsafe { read(editor, 0x80) }, 1.))
}

// ---- tests ---------------------------------------------------------------------------------

unsafe fn components(vehicle: usize, native: &Native) -> Vec<(usize, usize)> {
    let bodies: Ring = read(vehicle, 0);
    let mut all = Vec::new();
    for body in bodies.entries(8) {
        let body = read::<usize>(body, 0);
        let ring: Ring = read(body, native.layout.components);
        if ring.valid() {
            all.extend(ring.entries(8).map(|entry| (body, read::<usize>(entry, 0))));
        }
    }
    all
}

/// Everything an edit may touch, for before/after comparison.
unsafe fn state(vehicle: usize, native: &Native) -> Vec<u8> {
    let mut out = Vec::new();
    for (body, component) in components(vehicle, native) {
        out.extend((component as u64).to_le_bytes());
        for value in read::<[u8; 0x54]>(component, 0x18) {
            out.push(value);
        }
        for point in occupied_cells(component, native) {
            let hit = (native.lookup)(body, &point);
            out.push(u8::from(hit != 0 && read::<usize>(hit, 0) == component));
        }
    }
    let links: Ring = read(vehicle, 0x50);
    if links.valid() {
        for link in links.entries(0x30) {
            out.extend(read::<[u8; 0x2C]>(link, 0));
        }
    }
    out
}

unsafe fn link_owners(vehicle: usize, owner: &HashMap<Point, usize>) -> Vec<[usize; 2]> {
    let links: Ring = read(vehicle, 0x50);
    if !links.valid() {
        return Vec::new();
    }
    links
        .entries(0x30)
        .map(|link| [0, 12].map(|o| owner.get(&read::<Point>(link, o)).copied().unwrap_or(0)))
        .collect()
}

unsafe fn occupancy(vehicle: usize, native: &Native) -> HashMap<Point, usize> {
    components(vehicle, native)
        .into_iter()
        .flat_map(|(_, c)| occupied_cells(c, native).into_iter().map(move |cell| (cell, c)))
        .collect()
}

/// The flight model against what the server itself worked out for the spawned vehicle.
unsafe fn flight_tests(
    vehicle: usize,
    native: &Native,
    frame: &game::Frame,
    out: &mut String,
    check: &mut impl FnMut(&mut String, &str, bool, String),
) {
    const PHYSICS: usize = 0x6E0;
    let started = std::time::Instant::now();
    let flight = super::flight::analyse(&frame.flight);
    let _ = writeln!(out, "     flight model takes {:?}", started.elapsed());

    let bodies: Ring = read(vehicle, 0);
    let (mut worst, mut shift, mut lines) = (0f64, 0f64, String::new());
    let (mut pushed, mut expected) = (Vec::new(), Vec::new());
    for (entry, hull) in bodies.entries(8).zip(&flight.hulls) {
        let physics = read::<usize>(entry, 0) + PHYSICS;
        let area = read::<[f32; 58]>(physics, 0xD0 + 0x98).map(f64::from);
        let center = read::<[[f32; 3]; 58]>(physics, 0xD0 + 0x180);
        for face in 0..58 {
            worst = worst.max((area[face] - hull.area[face]).abs());
            if area[face] > 0. && hull.area[face] > 0. {
                for axis in 0..3 {
                    shift = shift.max((f64::from(center[face][axis]) - hull.center[face][axis]).abs());
                }
            }
        }
        let _ = write!(
            lines, " {:.3}/{:.3} m2 in {} faces;",
            hull.area.iter().sum::<f64>(), area.iter().sum::<f64>(), hull.faces
        );
        // Closed tanks push straight down on the body: position, then force.
        let forces: Ring = read(physics, 0xAB8);
        if forces.valid() {
            for force in forces.entries(0x30) {
                let force = read::<[f64; 6]>(force, 0);
                if force[3] == 0. && force[5] == 0. && force[4] < 0. {
                    pushed.push(-force[4]);
                }
            }
        }
    }
    check(out, "hull faces", worst < 1e-3 && shift < 2e-3, format!("mine/game{lines} worst area {worst:.5}, center {shift:.5}"));

    let mut prefab = 0.;
    for (body, component) in components(vehicle, native) {
        let definition = read::<usize>(component, 0x58);
        if matches!(read::<i32>(definition, 0xECC), 8 | 20) && read::<i32>(definition, 0x2AC) == 24 {
            let gravity = f64::from(read::<f32>(body, PHYSICS + 0x94C)) / 10.;
            prefab += gravity * read::<[f32; 13]>(component, 0x5A4).iter().map(|v| f64::from(*v)).sum::<f64>();
        }
    }
    let fluids: f64 = flight.fluids.iter().map(|f| f.mass).sum();
    let game = prefab + pushed.iter().sum::<f64>() / 10.;
    for fluid in &flight.fluids {
        expected.push(fluid.mass);
    }
    check(
        out, "fluid weight", (fluids - game).abs() <= 0.02 + game * 0.005,
        format!("mine {fluids:.3}, game {game:.3} ({prefab:.3} in prefab tanks, pushes {pushed:.2?}); {} tanks {expected:.2?}, {} open, {:.3} in pipes", flight.tanks, flight.open_tanks, flight.piped),
    );
    let mass = frame.mass + fluids;
    match flight.waterline(mass) {
        Some(height) => {
            let outline = flight.outline((height + 0.5).floor() as i32);
            let around: f64 = outline.iter().map(|[a, b]| (a[0] - b[0]).abs() + (a[1] - b[1]).abs()).sum();
            let _ = writeln!(out, "     floats with mass {mass:.1} at height {height:.3}, outline {} lines, {around} voxels", outline.len());
        },
        None => { let _ = writeln!(out, "     sinks with mass {mass:.1}"); },
    }
    let conditions = super::flight::Conditions {
        forward: flight.heading().unwrap_or([0., 0., 1.]), speed: 50., pitch: 5.,
    };
    match flight.lift(conditions) {
        Some(lift) => {
            let _ = writeln!(out, "     lift {:.2} N ({:.2} from wings) at {:.3?} m, flying {:?}",
                lift.force, lift.from_wings, lift.center, conditions.forward);
        },
        None => {
            let _ = writeln!(out, "     too little lift");
        },
    }
    for joint in &frame.joints {
        // The reach again, from the voxels themselves.
        let mut reach = 0f64;
        for (index, entry) in bodies.entries(8).enumerate() {
            let body: usize = read(entry, 0);
            for (own, component) in components(vehicle, native) {
                if own != body || Some(index) != joint.turns {
                    continue;
                }
                for cell in occupied_cells(component, native) {
                    for corner in 0..8 {
                        let d: [f64; 3] = std::array::from_fn(|i| {
                            f64::from(cell[i]) + if corner >> i & 1 == 1 { 0.5 } else { -0.5 } - joint.pivot[i]
                        });
                        let a = joint.axis;
                        let c = [d[1] * a[2] - d[2] * a[1], d[2] * a[0] - d[0] * a[2], d[0] * a[1] - d[1] * a[0]];
                        reach = reach.max(c.iter().map(|v| v * v).sum::<f64>().sqrt());
                    }
                }
            }
        }
        check(out, "joint", joint.turns.is_some() && (joint.reach - reach).abs() < 1e-6,
            format!("body {} turns {:?}, reach {:.3} (voxels {reach:.3}), pivot {:?} axis {:.0?} end {:.2?} limit {:?}",
                joint.body, joint.turns, joint.reach, joint.pivot, joint.axis, joint.zero, joint.limit));
    }
    for radar in &frame.radars {
        let game = f64::from(read::<f32>(radar.address, 0x470));
        if read::<i32>(read(radar.address, 0x58), 0x2AC) == 56 && radar.beam.fov[0] > 0. {
            check(out, "effective range", (radar.beam.range / game - 1.).abs() < 1e-4,
                format!("{} {:.1} m, game {game:.1} m", radar.name, radar.beam.range));
        }
    }
    for radar in &frame.radars {
        let _ = writeln!(out, "     radar {} at {:?} forward {:?} up {:?} {:?}",
            radar.name, radar.position, radar.forward, radar.up, radar.beam);
    }
}

/// The reader for spawned vehicles, on the server's own list of them.
unsafe fn world_tests(
    vehicle: usize,
    native: &Native,
    frame: &game::Frame,
    out: &mut String,
    check: &mut impl FnMut(&mut String, &str, bool, String),
) {
    let list = std::fs::read_to_string("selftest_world.txt").unwrap_or_default();
    let Ok(list) = usize::from_str_radix(list.trim(), 16) else { return };
    let mut eye = read::<Mat4>(vehicle, 0x190);
    let mut world = super::world::World::default();
    let mut found = Vec::new();
    // Mass and hull of everything else that is around, for blocks this vehicle does not have.
    let everyone: Ring = read(list, 0);
    let mut problems = Vec::new();
    for entry in everyone.entries(8) {
        let entry: usize = read(entry, 0);
        let other: usize = read(entry, 8);
        if read::<u8>(entry, 0) != 0 || read::<u32>(entry, 0x10) != 5 || other == 0 {
            continue;
        }
        let bodies: Ring = read(other, 0);
        if !bodies.valid() {
            continue;
        }
        let frame = game::frame(other, native);
        let name = frame.definitions.iter().map(|d| d.key.as_str()).filter(|k| *k != "01_block").take(4).collect::<Vec<_>>().join(" ");
        let mass = f64::from(read::<f32>(other, 0x29C));
        if (frame.mass - mass).abs() > 0.01 + mass * 1e-4 {
            problems.push(format!("{name}: mass {:.2}, game {mass:.2}", frame.mass));
        }
        let flight = super::flight::analyse(&frame.flight);
        for (entry, hull) in bodies.entries(8).zip(&flight.hulls) {
            let area: f64 = read::<[f32; 58]>(read::<usize>(entry, 0) + 0x6E0, 0xD0 + 0x98).iter().map(|v| f64::from(*v)).sum();
            let own: f64 = hull.area.iter().sum();
            if (area - own).abs() > 1e-3 {
                problems.push(format!("{name}: hull {own:.3}, game {area:.3} m2"));
            }
        }
    }
    check(out, "everything else", problems.is_empty(), format!("{} vehicles\n{}", everyone.count, problems.join("\n")));

    let started = std::time::Instant::now();
    for _ in 0..20 {
        let _ = world.around(list, eye, 1., 100., true);
    }
    let first = started.elapsed();
    let started = std::time::Instant::now();
    for _ in 0..30 {
        found = world.around(list, eye, 1., 100., true).unwrap_or_default();
    }
    let took = started.elapsed() / 30;
    let own = found
        .iter()
        .find(|near| frame.radars.iter().any(|r| near.radars.first().is_some_and(|own| own.address == r.address)));
    let names = |radars: &[game::Radar]| -> Vec<_> {
        radars.iter().map(|r| (r.address, r.body, r.position, r.forward, r.up, r.right)).collect()
    };
    let same = own.map_or(frame.radars.is_empty(), |near| names(&near.radars) == names(&frame.radars));
    check(out, "radars in the world", same,
        format!("{} here, {} vehicles with radars nearby, {took:?} a frame after {first:?}", frame.radars.len(), found.len()));
    if let Some(near) = own {
        for radar in &near.radars {
            let _ = writeln!(out, "     live {:?}, matrices {}", radar.beam, near.view.bodies.len());
        }
    }
    for near in &found {
        for weapon in &near.weapons {
            let path = weapon.path();
            let _ = writeln!(out, "     {}: from {:.3?} with {:.2?}, loaded {}, spread {:.5}", weapon.name, weapon.muzzle, weapon.velocity, weapon.loaded, weapon.spread);
            for (at, time) in path.points.iter().filter(|(_, time)| [0.1, 0.5, 1., 2., 3., 5.].iter().any(|t| (time - t).abs() < 0.004)) {
                let _ = writeln!(out, "        {time:.3} s {at:.3?}");
            }
            let _ = writeln!(out, "        ends {:.2?}, {:?}, {:.1} m/s, top {:.1}", path.points.last(), path.end, path.speed, path.top);
        }
    }
    for target in world.targets(&found) {
        let _ = writeln!(out, "     target {} {:.1} m, strength {:.3}, beam {}, found {}, box {:?}", target.name, target.distance, target.strength, target.in_beam, target.found, super::world::World::bounds(target.vehicle).map(|(_, a, b)| (a, b)));
        for contact in &target.contacts {
            let _ = writeln!(out, "        {}", super::contact_text(contact));
        }
    }
    for contact in &world.loose {
        let _ = writeln!(out, "     no vehicle: {} at {:.1?}", super::contact_text(contact), contact.at);
    }
    // As if the game had unloaded them: every vehicle but the first of the list is marked as gone for one look.
    let before: Vec<_> = found.iter().map(|near| (near.vehicle, near.radars.len())).collect();
    let ring = read::<super::transform_capture::Ring>(list, 0);
    let entries: Vec<usize> = ring.entries(8).map(|at| read::<usize>(at, 0)).filter(|&entry| read::<u8>(entry, 0) == 0).collect();
    for &entry in &entries {
        (entry as *mut u8).write_volatile(1);
    }
    let asleep = world.around(list, eye, 1., 100., true).unwrap_or_default();
    for &entry in &entries {
        (entry as *mut u8).write_volatile(0);
    }
    let kept = asleep.iter().filter(|near| near.asleep).count();
    let expected = before.iter().filter(|(_, radars)| *radars > 0).count();
    let moved = asleep.iter().any(|near| {
        found.iter().find(|old| old.vehicle == near.vehicle).is_some_and(|old| (0..16).any(|i| (old.view.vehicle[i] - near.view.vehicle[i]).abs() > 0.05))
    });
    check(out, "unloaded vehicles stay drawn", kept >= expected && !moved, format!("{kept} drawn, {} before, {expected} with radars", before.len()));

    let matrix = read::<Mat4>(vehicle, 0x190);
    eye[12] = matrix[12] + 150.;
    let far = world.around(list, eye, 1., 100., false).unwrap_or_default();
    let near = far.iter().filter(|near| (near.view.vehicle[12] - eye[12] + 150.).abs() < 10.).count();
    check(out, "nothing beyond 100 m", near == 0, String::new());
}

/// Every component saved as text, loaded back, and compared.
unsafe fn xml_tests(
    vehicle: usize,
    native: &Native,
    out: &mut String,
    check: &mut impl FnMut(&mut String, &str, bool, String),
) {
    use super::xml::{self, Element};
    let (mut kinds, mut problems) = (HashMap::<String, usize>::new(), Vec::new());
    for (_, component) in components(vehicle, native) {
        let definition = game::definition_of(component);
        let class = game::classes(component).first().copied().unwrap_or("").to_owned();
        let label = format!("{} {}", game::text(definition + 0x288), class.trim_start_matches("c_scene_vehicle_component"));
        if *kinds.entry(label.clone()).and_modify(|n| *n += 1).or_insert(1) > 3 || class == game::MICROCONTROLLER_CLASS {
            continue;
        }
        // Progress first, so that a crash names its block.
        log(&format!("     xml {label}"));
        let bytes = || xml::snapshot(component);
        let before = bytes();
        let element = xml::save(component);
        let printed = element.print();
        if Element::parse(&printed).as_ref() != Ok(&element) {
            problems.push(format!("{label}: print and parse differ: {printed}"));
        }
        let place = state(vehicle, native);
        let lists = || xml::NODE_LISTS.map(|list| {
            let ring: Ring = read(component, list);
            if xml::has_nodes(component) && ring.valid() { ring.entries(8).map(|e| read::<usize>(e, 0)).collect::<Vec<_>>() } else { Vec::new() }
        });
        let nodes = lists();
        xml::load(component, &element);
        let again = xml::save(component);
        if again != element {
            problems.push(format!("{label}: changed\n{printed}\n{}", again.print()));
        }
        if let Some(before) = &before {
            xml::restore(component, before);
        } else {
            problems.push(format!("{label}: no snapshot"));
        }
        if bytes() != before {
            problems.push(format!("{label}: snapshot differs"));
        }
        // Steam and fuel keep their nodes outside of the block and get new ones.
        if lists().map(|l| l.len()) != nodes.clone().map(|l| l.len())
            || lists()[..4] != nodes[..4]
        {
            problems.push(format!("{label}: nodes differ {nodes:x?} {:x?}", lists()));
        }
        if state(vehicle, native) != place {
            problems.push(format!("{label}: vehicle state differs"));
        }
        if kinds[&label] == 1 {
            let _ = writeln!(out, "       {label}: {}", printed.replace('\n', " ").replace("  ", " "));
        }
    }
    let _ = writeln!(out, "     {} kinds of blocks", kinds.len());

    // Edits the way the window sends them.
    let editor = EDITOR.load(Ordering::Acquire);
    let mut edited = 0;
    for (_, component) in components(vehicle, native) {
        let class = game::classes(component).first().copied().unwrap_or("");
        let change = |element: &mut Element| -> Option<(String, String)> {
            let (name, value) = match class {
                "c_scene_vehicle_component_radar" => ("m_sweep_mode", "3"),
                "c_scene_vehicle_component_water" => ("fluid_fill", "0.25"),
                "c_scene_vehicle_component_block" => ("bc", "FF8000"),
                "c_scene_vehicle_component_wheel_advanced" => ("grip_factor", "0.5"),
                "c_scene_vehicle_component_button" => ("custom_name", "a \"b\" <c> & d"),
                _ => return None,
            };
            element.attributes.retain(|(key, _)| key != name);
            element.attributes.push((name.to_owned(), value.to_owned()));
            Some((name.to_owned(), value.to_owned()))
        };
        let mut element = xml::save(component);
        let Some((name, value)) = change(&mut element) else { continue };
        element.children.retain(|child| child.name != xml::SLOTS);
        if class.ends_with("block") && edited > 40 {
            continue;
        }
        let before = xml::snapshot(component);
        // Through the text, like the player.
        let element = Element::parse(&element.print()).unwrap();
        match game::execute(editor, Command::Xml(component, element), native) {
            Ok(outcome) => {
                edited += 1;
                let now = xml::save(component);
                if now.attribute(&name) != Some(value.as_str()) {
                    problems.push(format!("{class} {name}: {:?} {}", now.attribute(&name), outcome.message));
                }
                if let Err(e) = game::restore(editor, outcome.undo.unwrap(), native) {
                    problems.push(format!("{class} undo: {e}"));
                }
                if xml::snapshot(component) != before {
                    problems.push(format!("{class} {name}: not undone"));
                }
            },
            Err(e) => problems.push(format!("{class} {name}: {e}")),
        }
        let refused = |edit: &dyn Fn(&mut Element)| {
            let mut element = xml::save(component);
            edit(&mut element);
            game::execute(editor, Command::Xml(component, element), native).is_err()
        };
        let set = |element: &mut Element, name: &str, value: &str| {
            element.attributes.retain(|(key, _)| key != name);
            element.attributes.push((name.to_owned(), value.to_owned()));
        };
        if !refused(&|e| set(e, "r", "0,1,0,1,0,0,0,0,-1"))
            || !refused(&|e| set(e, "sc", "9999"))
            || !refused(&|e| set(e, "m_fov_x", "nan"))
            || !refused(&|e| e.children.retain(|c| c.name != "vp") )
                && xml::save(component).child("vp").is_some_and(|vp| !vp.attributes.is_empty())
        {
            problems.push(format!("{class}: a dangerous edit was accepted"));
        }
        if xml::snapshot(component) != before {
            problems.push(format!("{class}: a refused edit changed something"));
        }
    }
    let _ = writeln!(out, "     {edited} blocks edited as text and undone");
    check(out, "xml", problems.is_empty(), problems.join("\n"));
}

#[allow(clippy::too_many_lines)]
unsafe fn tests(editor: usize, vehicle: usize, native: &Native, out: &mut String) {
    let mut failures = 0;
    let mut check = |out: &mut String, name: &str, ok: bool, info: String| {
        failures += u32::from(!ok);
        let _ = writeln!(out, "{} {name}: {info}", if ok { "ok  " } else { "FAIL" });
    };

    let all = components(vehicle, native);
    let frame = game::frame(vehicle, native);
    let total = read::<f32>(vehicle, 0x29C);
    check(out, "components", frame.components.len() == all.len(), format!("{}", all.len()));
    check(
        out, "mass", (frame.mass - f64::from(total)).abs() < 0.5 + f64::from(total) * 0.001,
        format!("summed {:.2}, game {total:.2}", frame.mass),
    );
    let owner = occupancy(vehicle, native);
    let owners = link_owners(vehicle, &owner);
    check(
        out, "wire ends", owners.iter().flatten().all(|&c| c != 0),
        format!("{} wires, every end on a component", owners.len()),
    );
    check(
        out, "voxels", frame.voxels as usize == owner.len(),
        format!("{} counted, {} occupied", frame.voxels, owner.len()),
    );
    let _ = writeln!(out, "     size {:?}, center of mass {:?}, {} colors, {} types",
        frame.size, frame.center_of_mass, frame.palette.len(), frame.definitions.len());

    let started = std::time::Instant::now();
    for _ in 0..20 {
        std::hint::black_box(game::frame(vehicle, native));
    }
    let _ = writeln!(out, "     snapshot takes {:?}", started.elapsed() / 20);

    flight_tests(vehicle, native, &frame, out, &mut check);
    world_tests(vehicle, native, &frame, out, &mut check);

    let original = state(vehicle, native);

    // Moves and turns: compare the verdict with an independent occupancy map, then undo.
    let (mut moved, mut blocked, mut wired) = (0, 0, 0);
    let mut problems: Vec<String> = Vec::new();
    for &(body, component) in &all {
        let position = read::<Point>(component, 0x18);
        let matrix = read::<[i32; 9]>(component, 0x30);
        let cells = occupied_cells(component, native);
        let instance: Ring = {
            let custom = read::<usize>(read(component, 0), native_custom(native));
            let custom: unsafe extern "system" fn(usize) -> usize = std::mem::transmute(custom);
            let instance = custom(component);
            if instance == 0 {
                read(read::<usize>(component, 0x58), native.layout.definition_cells)
            } else {
                read(instance, native_instance(native))
            }
        };
        let locals: Vec<Point> =
            instance.entries(native.layout.stride).map(|e| read(e, 0)).collect();
        let mut commands: Vec<(Command, Point, [i32; 9])> = Vec::new();
        for by in [[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1], [9, 40, 7]]
        {
            let target = std::array::from_fn(|i| position[i] + by[i]);
            commands.push((Command::Move(component, by), target, matrix));
        }
        for axis in 0..3 {
            // Rotation by hand: columns of the matrix are world axes.
            let mut turned = matrix;
            for row in 0..3 {
                let v = [matrix[row * 3], matrix[row * 3 + 1], matrix[row * 3 + 2]];
                let r = match axis {
                    0 => [v[0], -v[2], v[1]],
                    1 => [v[2], v[1], -v[0]],
                    _ => [-v[1], v[0], v[2]],
                };
                turned[row * 3..row * 3 + 3].copy_from_slice(&r);
            }
            commands.push((Command::Rotate(component, axis), position, turned));
        }
        for (command, target, rotation) in commands {
            let wanted: Vec<_> = locals.iter().map(|&l| cell(target, rotation, l)).collect();
            let free = wanted.iter().all(|c| {
                c.is_some_and(|c| owner.get(&c).map_or(true, |&other| other == component))
            }) && wanted.iter().collect::<HashSet<_>>().len() == wanted.len();
            let label = format!("{command:?}");
            match game::execute(editor, command, native) {
                Ok(outcome) => {
                    moved += 1;
                    if !free {
                        problems.push(format!("{label} accepted but occupied"));
                    }
                    let now: HashSet<Point> = occupied_cells(component, native).into_iter().collect();
                    let want: HashSet<Point> = wanted.into_iter().flatten().collect();
                    if now != want {
                        problems.push(format!("{label} wrong cells"));
                    }
                    for point in &want {
                        let hit = (native.lookup)(body, point);
                        if hit == 0 || read::<usize>(hit, 0) != component {
                            problems.push(format!("{label} cell missing from the octree"));
                        }
                    }
                    for point in &cells {
                        let hit = (native.lookup)(body, point);
                        if hit != 0 && !want.contains(point) {
                            problems.push(format!("{label} left a cell behind"));
                        }
                    }
                    let after = occupancy(vehicle, native);
                    if link_owners(vehicle, &after) != owners {
                        problems.push(format!("{label} lost a wire"));
                    }
                    wired += usize::from(owners.iter().flatten().any(|&c| c == component));
                    if let Err(e) = game::restore(editor, outcome.undo.unwrap(), native) {
                        problems.push(format!("{label} undo: {e}"));
                    }
                },
                Err(error) => {
                    blocked += 1;
                    if free {
                        problems.push(format!("{label} refused: {error}"));
                    }
                },
            }
        }
    }
    problems.truncate(12);
    check(out, "move and turn", problems.is_empty(),
        format!("{moved} applied and undone ({wired} on wired components), {blocked} blocked {problems:?}"));
    check(out, "state after undo", state(vehicle, native) == original, "byte-identical".to_owned());

    // Every editable field: write, read back, undo.
    let (mut fields, mut problems) = (0, Vec::new());
    for &(_, component) in &all {
        let detail = game::detail(vehicle, component, &frame, native);
        for (field, value) in &detail.fields {
            let new = match (field.kind, value) {
                (Kind::F32, _) => Value::F32(12.5),
                (Kind::Bool, Value::Bool(b)) => Value::Bool(!b),
                (Kind::Text, _) => Value::Text("x".repeat(70)),
                (Kind::Property, _) => Value::Property("123.25".to_owned(), 123.25),
                _ => continue,
            };
            let command =
                Command::Set { component, field, value: new.clone(), all: false };
            match game::execute(editor, command, native) {
                Ok(outcome) => {
                    fields += 1;
                    let get = || {
                        let detail = game::detail(vehicle, component, &frame, native);
                        detail.fields.into_iter().find(|(f, _)| std::ptr::eq(*f, *field)).unwrap().1
                    };
                    if get() != new {
                        problems.push(format!("{} {} not written", detail.class, field.name));
                    }
                    let _ = game::restore(editor, outcome.undo.unwrap(), native);
                    let same = match (get(), value) {
                        (Value::F32(a), Value::F32(b)) => a.to_bits() == b.to_bits(),
                        (a, b) => a == *b,
                    };
                    if !same {
                        problems.push(format!("{} {} not restored", detail.class, field.name));
                    }
                },
                Err(e) => problems.push(format!("{} {}: {e}", detail.class, field.name)),
            }
        }
    }
    problems.truncate(12);
    check(out, "properties", problems.is_empty(), format!("{fields} written and undone {problems:?}"));

    xml_tests(vehicle, native, out, &mut check);

    // One property on every component of a type.
    if let Some((component, field)) = all.iter().find_map(|&(_, c)| {
        let d = game::detail(vehicle, c, &frame, native);
        (d.same > 1)
            .then(|| d.fields.iter().find(|f| f.0.kind == Kind::F32).map(|f| (c, f.0)))
            .flatten()
    }) {
        let detail = game::detail(vehicle, component, &frame, native);
        let command = Command::Set { component, field, value: Value::F32(3.5), all: true };
        let result = game::execute(editor, command, native);
        let hits = all
            .iter()
            .filter(|&&(_, c)| {
                read::<usize>(c, 0x58) == detail.definition
                    && (read::<f32>(c, field.offset) - 3.5).abs() < 1e-6
            })
            .count();
        let ok = result.is_ok() && hits == detail.same as usize;
        check(out, "set on all of a type", ok, format!("{hits} of {} {}", detail.same, detail.name));
        if let Ok(outcome) = result {
            let _ = game::restore(editor, outcome.undo.unwrap(), native);
        }
    }

    // Names: allowed only where the class has one.
    let (mut named, mut refused, mut problems) = (0, 0, Vec::new());
    for &(_, component) in &all {
        let before = game::detail(vehicle, component, &frame, native);
        for name in ["Test name", &"long ".repeat(60), ""] {
            match game::execute(editor, Command::Rename(component, name.to_owned()), native) {
                Ok(outcome) => {
                    named += 1;
                    let now = game::detail(vehicle, component, &frame, native).label;
                    if now.as_deref() != Some(name) {
                        problems.push(format!("{} got {now:?}", before.name));
                    }
                    let _ = game::restore(editor, outcome.undo.unwrap(), native);
                },
                Err(_) => {
                    refused += 1;
                    if before.label.is_some() {
                        problems.push(format!("{} refused", before.name));
                    }
                },
            }
        }
        if game::detail(vehicle, component, &frame, native).label != before.label {
            problems.push(format!("{} not restored", before.name));
        }
    }
    problems.truncate(12);
    check(out, "names", problems.is_empty(), format!("{named} set and undone, {refused} refused on nameless blocks {problems:?}"));

    // Every wire on a component has to be explained by one of its nodes.
    let mut unexplained = 0;
    let mut ends = 0;
    for &(_, component) in &all {
        let detail = game::detail(vehicle, component, &frame, native);
        ends += detail.links.len();
        if detail.links.iter().any(|(link, _)| !detail.nodes.iter().any(|n| n.kind == link.kind && n.links > 0)) {
            unexplained += 1;
        }
    }
    check(out, "nodes and wires", unexplained == 0, format!("{ends} wire ends, {unexplained} components with a wire on no node"));

    // Paint.
    let (from, uses) = frame.palette[0];
    let to = [1, 2, 3];
    let result = game::execute(editor, Command::Recolor { from, to }, native);
    let palette = game::frame(vehicle, native).palette;
    let ok = result.is_ok()
        && !palette.iter().any(|(c, _)| *c == from)
        && palette.iter().any(|(c, n)| *c == to && *n == uses);
    check(out, "recolor", ok, format!("{from:?} on {uses} components"));
    if let Ok(outcome) = result {
        let _ = game::restore(editor, outcome.undo.unwrap(), native);
    }
    check(out, "palette after undo", game::frame(vehicle, native).palette == frame.palette, String::new());

    // Bad requests.
    let bogus = game::execute(editor, Command::Move(0x1234, [1, 0, 0]), native).is_err()
        && game::execute(editor, Command::Rename(0x1234, "x".into()), native).is_err();
    check(out, "stale component refused", bogus, String::new());
    ((editor + 0xEB4) as *mut i32).write(3);
    let mode = game::execute(editor, Command::Move(all[0].1, [0, 90, 0]), native).is_err();
    ((editor + 0xEB4) as *mut i32).write(0);
    check(out, "move refused outside build mode", mode, String::new());

    // A selection has to survive every editor tool, follow the component and end with it.
    let tick = || {
        for _ in 0..3 {
            if let Some(selection) = transform_capture::snapshot() {
                transform_capture::update_selection(editor, selection, native);
            }
        }
        transform_capture::snapshot().map(|s| (s.component, s.position))
    };
    let _ = transform_capture::enable_tools(true);
    let (body, chosen) = all[all.len() / 2];
    let place = (chosen + native.layout.position) as *mut Point;
    let home = place.read_unaligned();
    let mut lost = Vec::new();
    for mode in 0..=10 {
        ((editor + 0xEB4) as *mut i32).write(mode);
        let _ = game::execute(editor, Command::Select(chosen), native);
        if tick() != Some((chosen, home)) {
            lost.push(mode);
        }
    }
    ((editor + 0xEB4) as *mut i32).write(0);
    check(out, "selection stays in every editor mode", lost.is_empty(), format!("lost in {lost:?}"));
    let away = [home[0] + 1, home[1], home[2]];
    place.write_unaligned(away);
    let followed = tick() == Some((chosen, away));
    place.write_unaligned(home);
    check(out, "selection follows a moved component", followed && tick() == Some((chosen, home)), String::new());
    let ring = body + native.layout.components;
    let slot = read::<Ring>(ring, 0).entries(8).find(|&e| read::<usize>(e, 0) == chosen).unwrap();
    (slot as *mut usize).write(0);
    let gone = tick().is_none();
    (slot as *mut usize).write(chosen);
    let gone = gone && transform_capture::ended().is_some_and(|why| why.contains("removed"));
    check(out, "selection ends with the component", gone, format!("{:?}", transform_capture::ended()));

    check(out, "final state", state(vehicle, native) == original, "byte-identical".to_owned());
    let kinds: HashSet<_> = frame.links.iter().map(|l| l.kind).collect();
    let _ = writeln!(out, "     wire types {kinds:?}");
    let mut shown = HashSet::new();
    for &(_, component) in &all {
        for node in game::detail(vehicle, component, &frame, native).nodes {
            if shown.insert((node.kind, node.output)) {
                let _ = writeln!(out, "     node type {} output={} e.g. {:?}", node.kind, node.output, node.label);
            }
        }
    }
    let _ = writeln!(out, "{failures} failure(s)");
}

fn native_custom(native: &Native) -> usize {
    native.layout.custom_slot()
}

fn native_instance(native: &Native) -> usize {
    native.layout.instance_offset()
}

// ---- live window ---------------------------------------------------------------------------

unsafe fn camera(editor: usize, vehicle: usize, native: &Native) {
    let tf = read::<Mat4>(vehicle, 0x190);
    let bodies: Ring = read(vehicle, 0);
    if !bodies.valid() {
        return;
    }
    let mut cubes = Vec::new();
    let (mut min, mut max) = ([f64::MAX; 3], [f64::MIN; 3]);
    for (body, component) in components(vehicle, native) {
        let body = read::<[f32; 16]>(body, 0x270).map(f64::from);
        let [r, g, b, _] = read::<[u8; 4]>(component, 0x60);
        for point in occupied_cells(component, native) {
            // Written out separately from game::project on purpose.
            let p = point.map(|v| f64::from(v) * VOXEL);
            let q: [f64; 3] = std::array::from_fn(|i| body[i] * p[0] + body[4 + i] * p[1] + body[8 + i] * p[2] + body[12 + i]);
            let w: [f64; 3] = std::array::from_fn(|i| tf[i] * q[0] + tf[4 + i] * q[1] + tf[8 + i] * q[2] + tf[12 + i]);
            for i in 0..3 {
                min[i] = min[i].min(w[i]);
                max[i] = max[i].max(w[i]);
            }
            cubes.push((w, [r, g, b]));
        }
    }
    let center: [f64; 3] = std::array::from_fn(|i| (min[i] + max[i]) / 2.);
    let radius = (0..3).map(|i| max[i] - min[i]).fold(1., f64::max);
    // Angle, height and distance can be set in a file.
    let place = std::fs::read_to_string("selftest_camera.txt").unwrap_or_default();
    let mut place = place.split_whitespace().filter_map(|v| v.parse::<f64>().ok());
    let mut place = |usual: f64| place.next().unwrap_or(usual);
    let (angle, height, away) = (place(0.7), place(0.5), place(1.35));
    let back = [angle.sin() * 0.85, height, angle.cos() * 0.85];
    let len = back.iter().map(|v| v * v).sum::<f64>().sqrt();
    let back = back.map(|v| v / len);
    let right = {
        let l = (back[0] * back[0] + back[2] * back[2]).sqrt();
        [back[2] / l, 0., -back[0] / l]
    };
    let up = [
        back[1] * right[2] - back[2] * right[1],
        back[2] * right[0] - back[0] * right[2],
        back[0] * right[1] - back[1] * right[0],
    ];
    let eye: [f64; 3] = std::array::from_fn(|i| center[i] + back[i] * radius * away);
    let dot = |a: [f64; 3], b: [f64; 3]| a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    let view = [
        right[0], up[0], back[0], 0., right[1], up[1], back[1], 0., right[2], up[2], back[2], 0.,
        -dot(right, eye), -dot(up, eye), -dot(back, eye), 1.,
    ];
    let f = 1. / (0.5f64).tan();
    let (near, far) = (0.1, 1000.);
    let projection = [
        f / (1400. / 900.), 0., 0., 0., 0., f, 0., 0., 0., 0., (far + near) / (near - far), -1.,
        0., 0., 2. * far * near / (near - far), 0.,
    ];
    let world = [
        right[0], right[1], right[2], 0., up[0], up[1], up[2], 0., -back[0], -back[1], -back[2],
        0., eye[0], eye[1], eye[2], 1.,
    ];
    ((editor + 0x78 + 0x8) as *mut Mat4).write_unaligned(world);
    ((editor + 0x78 + 0x278) as *mut f32).write_unaligned(1.);

    #[allow(clippy::cast_possible_truncation)]
    let cubes = cubes
        .into_iter()
        .map(|(w, c)| (std::array::from_fn(|i| (w[i] - eye[i]) as f32), c))
        .collect();
    let mut rotation = view;
    rotation[12] = 0.;
    rotation[13] = 0.;
    rotation[14] = 0.;
    *SCENE.lock().unwrap() = (cubes, projection, rotation);
}

mod window {
    use super::SCENE;
    use winapi::um::wingdi::{
        ChoosePixelFormat, SetPixelFormat, SwapBuffers, PFD_DOUBLEBUFFER, PFD_DRAW_TO_WINDOW,
        PFD_SUPPORT_OPENGL, PIXELFORMATDESCRIPTOR,
    };
    use winapi::um::wingdi::{wglCreateContext, wglMakeCurrent};
    use winapi::um::winuser::{
        CreateWindowExA, DefWindowProcA, DispatchMessageA, GetDC, PeekMessageA, RegisterClassA,
        TranslateMessage, CS_OWNDC, PM_REMOVE, WNDCLASSA, WS_POPUP, WS_VISIBLE,
    };

    #[link(name = "opengl32")]
    extern "system" {
        fn glClearColor(r: f32, g: f32, b: f32, a: f32);
        fn glClear(mask: u32);
        fn glEnable(cap: u32);
        fn glDisable(cap: u32);
        fn glMatrixMode(mode: u32);
        fn glLoadMatrixd(m: *const f64);
        fn glBegin(mode: u32);
        fn glEnd();
        fn glVertex3f(x: f32, y: f32, z: f32);
        fn glColor3ub(r: u8, g: u8, b: u8);
        fn glViewport(x: i32, y: i32, w: i32, h: i32);
    }

    unsafe extern "system" fn proc(
        h: winapi::shared::windef::HWND,
        m: u32,
        w: usize,
        l: isize,
    ) -> isize {
        DefWindowProcA(h, m, w, l)
    }

    #[allow(clippy::cast_possible_truncation)]
    pub unsafe fn run() {
        let name = c"selftest".as_ptr();
        let mut class: WNDCLASSA = std::mem::zeroed();
        class.style = CS_OWNDC;
        class.lpfnWndProc = Some(proc);
        class.lpszClassName = name;
        RegisterClassA(&class);
        let null: *mut u8 = std::ptr::null_mut();
        let window = CreateWindowExA(
            0, name, name, WS_POPUP | WS_VISIBLE, 0, 0, 1400, 900, null.cast(), null.cast(),
            null.cast(), null.cast(),
        );
        let dc = GetDC(window);
        let mut format: PIXELFORMATDESCRIPTOR = std::mem::zeroed();
        format.nSize = std::mem::size_of::<PIXELFORMATDESCRIPTOR>() as u16;
        format.nVersion = 1;
        format.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        format.cColorBits = 32;
        format.cDepthBits = 24;
        SetPixelFormat(dc, ChoosePixelFormat(dc, &format), &format);
        let context = wglCreateContext(dc);
        wglMakeCurrent(dc, context);
        super::log(&format!("     window {window:?} context {context:?}\n"));
        loop {
            let mut message = std::mem::zeroed();
            while PeekMessageA(&mut message, null.cast(), 0, 0, PM_REMOVE) != 0 {
                TranslateMessage(&message);
                DispatchMessageA(&message);
            }
            draw();
            SwapBuffers(dc);
            std::thread::sleep(std::time::Duration::from_millis(50));
        }
    }

    unsafe fn draw() {
        const FACES: [([usize; 4], f32); 6] = [
            ([0, 1, 3, 2], 0.6), ([4, 5, 7, 6], 0.75), ([0, 1, 5, 4], 0.45),
            ([2, 3, 7, 6], 1.0), ([0, 2, 6, 4], 0.7), ([1, 3, 7, 5], 0.85),
        ];
        glViewport(0, 0, 1400, 900);
        glClearColor(0.16, 0.18, 0.22, 1.);
        glClear(0x4100);
        glEnable(0x0B71);
        let scene = SCENE.lock().unwrap();
        glMatrixMode(0x1701);
        glLoadMatrixd(scene.1.as_ptr());
        glMatrixMode(0x1700);
        glLoadMatrixd(scene.2.as_ptr());
        glBegin(7);
        for (c, color) in &scene.0 {
            for (corners, shade) in FACES {
                #[allow(clippy::cast_sign_loss)]
                let [r, g, b] = color.map(|v| (f32::from(v) * shade) as u8);
                glColor3ub(r, g, b);
                for i in corners {
                    let h = |bit: usize| if i >> bit & 1 == 1 { 0.12 } else { -0.12 };
                    glVertex3f(c[0] + h(0), c[1] + h(1), c[2] + h(2));
                }
            }
        }
        glEnd();
        glDisable(0x0B71);
    }
}
