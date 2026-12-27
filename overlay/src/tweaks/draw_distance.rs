//! Lets the player see further: view distance, fog, trees and the parts of vehicles.
//!
//! Nothing changes until one of the sliders is moved. The game's own slider ends at 20 km. The fog has
//! a floor that hides everything beyond that, so it is lowered along with it. Vehicles and objects
//! vanish where the game unloads them, 2100 m from every player; that distance can be raised too.

use std::sync::{Arc, Mutex};

use anyhow::{ensure, Context};
use hudhook::imgui::{SliderFlags, Ui};
use memory_rs::{
    generate_aob_pattern,
    internal::injections::{Inject, Injection},
};

use super::{editor_tools::world, MemoryRegionExt, Tweak, TweakBuilder, TweakConfig};

const METRES: u32 = 20_000;
/// Metres at which the running world loads and unloads things, as the game starts it with. Each is followed by its square.
/// The first two are for vehicles and objects, the others are kept in step with them.
const LOADING: [f32; 5] = [1900., 2100., 2500., 1600., 1800.];
const LOADED: u32 = 1900;
const PARTS: u32 = 750;
const TREES: u32 = 1500;

/// The game's fog reaches 0.8 % visibility at this divided by the density.
const FOG_REACH: f32 = 4.8;
const FOG_FLOOR: f32 = 0.00024;

#[derive(Clone, Copy)]
struct Distance {
    on: bool,
    metres: u32,
}

struct Patches {
    loaded: Distance,
    view: Distance,
    parts: Distance,
    trees: Distance,
    /// `mov eax, 20000 / ja +8`: the distance used above 6 km. Made to apply always.
    distance: Injection,
    fog: Injection,
    detail: Injection,
}

impl Patches {
    fn apply(&mut self) {
        if self.view.on {
            self.distance.f_new = distance_code(self.view.metres);
            self.distance.inject();
            self.fog.f_new = fog_floor(self.view.metres).to_le_bytes().to_vec();
            self.fog.inject();
        } else {
            self.distance.remove_injection();
            self.fog.remove_injection();
        }
        if self.parts.on {
            #[allow(clippy::cast_precision_loss)]
            let squared = (self.parts.metres as f32).powi(2);
            self.detail.f_new = squared.to_le_bytes().to_vec();
            self.detail.inject();
        } else {
            self.detail.remove_injection();
        }
    }
}

fn distance_code(metres: u32) -> Vec<u8> {
    let mut code = vec![0xB8]; // MOV EAX, metres
    code.extend_from_slice(&metres.to_le_bytes());
    code.extend_from_slice(&[0xEB, 0x08]); // JMP +8
    code
}

fn fog_floor(metres: u32) -> f32 {
    #[allow(clippy::cast_precision_loss)]
    FOG_FLOOR.min(FOG_REACH / metres as f32)
}

struct Row {
    name: &'static str,
    /// Shown on the slider while the game decides.
    off: &'static str,
    tooltip: &'static str,
    switch: &'static str,
    key: &'static str,
    min: u32,
    max: u32,
    field: fn(&mut Patches) -> &mut Distance,
}

const ROWS: [Row; 4] = [
    Row {
        name: "Vehicles stay loaded",
        off: "game's own, 1900 m",
        tooltip: "How far from you vehicles, people and objects keep existing, moving and running their logic.\nThe game's own: loaded within 1900 m, unloaded beyond 2100 m. This is what cuts off radars, and everything else, when you leave your vehicle behind.\nWorks where the world is yours: single player, or hosting. Everything within the distance costs processor time, so raise it only as far as you need.",
        switch: "change_loaded",
        key: "loaded_metres",
        min: 1900,
        max: 20_000,
        field: |patches| &mut patches.loaded,
    },
    Row {
        name: "View distance",
        off: "game's own setting",
        tooltip: "Land, sea and everything on it.\nThe game's own: View Distance in its settings, which ends at 20000, and always 20000 when you fly above 6 km.\nTwice the distance is four times the land to draw. The haze gets thinner to match.",
        switch: "change_view",
        key: "view_metres",
        min: 1000,
        max: 60_000,
        field: |patches| &mut patches.view,
    },
    Row {
        name: "Vehicle parts",
        off: "game's own, 750 m",
        tooltip: "Wheels, radars, turrets and all other blocks with a model of their own.\nFurther away only the hull is drawn.",
        switch: "change_parts",
        key: "parts_metres",
        min: 100,
        max: 10_000,
        field: |patches| &mut patches.parts,
    },
    Row {
        name: "Trees",
        off: "game's own, 500 to 1500 m",
        tooltip: "Real trees up to here.\nThe game's own: 500, 1000 or 1500, depending on its Tree Quality.",
        switch: "change_trees",
        key: "trees_metres",
        min: 100,
        max: 6000,
        field: |patches| &mut patches.trees,
    },
];

pub struct DrawDistanceTweak {
    patches: Arc<Mutex<Patches>>,
    /// Where the game keeps the distances of the trees, and what they were.
    trees: Option<(usize, [f64; 2])>,
    /// Where the running world's loading distances are, once changed.
    loading: Option<usize>,
}

type Loading = [[f32; 2]; 5];

/// The game's distances, moved out so that the first one is `metres`.
fn loading(metres: u32) -> Loading {
    #[allow(clippy::cast_precision_loss)]
    let more = metres.max(LOADED) as f32 - LOADING[0];
    LOADING.map(|d| [d + more, (d + more) * (d + more)])
}

impl TweakConfig for DrawDistanceTweak {
    const CONFIG_ID: &'static str = "draw_distance_tweak";
}

/// The number an instruction loads: `at` is where its 32-bit displacement sits, at its end.
fn operand(at: usize) -> usize {
    let displacement = unsafe { (at as *const i32).read_unaligned() };
    (at + 4).wrapping_add_signed(displacement as isize)
}

fn constant(builder: &TweakBuilder, at: usize, expected: f32) -> anyhow::Result<Injection> {
    let address = operand(at);
    builder.check_unpatched(address, 4)?;
    let value = unsafe { (address as *const f32).read_unaligned() };
    ensure!((value - expected).abs() <= expected * 0.001, "found {value} instead of {expected}");
    Ok(Injection::new(address, value.to_le_bytes().to_vec()))
}

impl Tweak for DrawDistanceTweak {
    fn new(builder: &mut TweakBuilder) -> anyhow::Result<Self> {
        builder.set_page(crate::menu::Page::DrawDistance);

        #[rustfmt::skip]
        let distance = builder.injection(
            generate_aob_pattern![
                0xB8, 0x20, 0x4E, 0x00, 0x00,                   // MOV  EAX, 20000
                0x77, 0x08,                                     // JA   +8
                0x41, 0x8B, 0x84, 0x24, _, _, 0x00, 0x00,       // MOV  EAX, [R12 + view distance]
                0x41, 0x89, 0x84, 0x24                          // MOV  [R12 + used distance], EAX
            ],
            distance_code(METRES),
            super::InjectAt::Start,
        ).context("Error finding the view distance")?;

        #[rustfmt::skip]
        let fog = builder.region.scan_aob_single(&generate_aob_pattern![
            0xF3, 0x0F, 0x59, 0x05, _, _, _, _,                 // MULSS XMM0, [0.01476]
            0xF3, 0x0F, 0x58, 0x05, _, _, _, _,                 // ADDSS XMM0, [0.00024]
            0xF3, 0x0F, 0x5F, 0xC8                              // MAXSS XMM1, XMM0
        ]).context("Error finding the fog")?;
        let fog = constant(builder, fog + 12, FOG_FLOOR).context("Fog")?;

        #[rustfmt::skip]
        let detail = builder.region.scan_aob_single(&generate_aob_pattern![
            0xF3, 0x44, 0x0F, 0x10, 0x0D, _, _, _, _,           // MOVSS XMM9
            0xF3, 0x44, 0x0F, 0x10, 0x1D, _, _, _, _,           // MOVSS XMM11, [750 * 750]
            0xF3, 0x44, 0x0F, 0x10, 0x25, _, _, _, _,           // MOVSS XMM12, [150 * 150]
            0xF3, 0x44, 0x0F, 0x10, 0x2D, _, _, _, _,           // MOVSS XMM13
            0xF3, 0x44, 0x0F, 0x10, 0x3D                        // MOVSS XMM15
        ]).context("Error finding the distance of vehicle parts")?;
        let detail = constant(builder, detail + 14, 750. * 750.).context("Vehicle parts")?;

        let patches = Arc::new(Mutex::new(Patches {
            loaded: Distance { on: false, metres: LOADED },
            view: Distance { on: false, metres: METRES },
            parts: Distance { on: false, metres: PARTS },
            trees: Distance { on: false, metres: TREES },
            distance,
            fog,
            detail,
        }));

        Ok(Self { patches, trees: None, loading: None })
    }

    fn load_config(&mut self, config: &toml::value::Table) -> anyhow::Result<()> {
        let mut patches = self.patches.lock().unwrap();
        for row in &ROWS {
            let distance = (row.field)(&mut patches);
            if let Some(on) = config.get(row.switch).and_then(toml::Value::as_bool) {
                distance.on = on;
            }
            let metres = config.get(row.key).and_then(toml::Value::as_integer);
            if let Some(metres) = metres.and_then(|metres| u32::try_from(metres).ok()) {
                distance.metres = metres.clamp(row.min, row.max);
            }
        }
        patches.apply();
        Ok(())
    }

    fn save_config(&mut self) -> anyhow::Result<toml::value::Table> {
        let mut patches = self.patches.lock().unwrap();
        let mut table = toml::value::Table::new();
        for row in &ROWS {
            let distance = *(row.field)(&mut patches);
            table.insert(row.switch.to_owned(), toml::Value::Boolean(distance.on));
            table.insert(row.key.to_owned(), toml::Value::Integer(distance.metres.into()));
        }
        Ok(table)
    }

    fn reset_to_default(&mut self) {
        self.off();
    }

    fn reset_to_vanilla(&mut self) {
        self.off();
    }

    fn render(&mut self, ui: &Ui) -> anyhow::Result<()> {
        self.sliders(ui);
        Ok(())
    }

    fn uninit(&mut self) -> anyhow::Result<()> {
        self.restore_trees();
        self.restore_loading();
        self.off();
        Ok(())
    }

    fn constant_render(&mut self, _ui: &Ui) -> anyhow::Result<()> {
        self.load_far();
        let (on, far) = {
            let patches = self.patches.lock().unwrap();
            (patches.trees.on, f64::from(patches.trees.metres))
        };
        if !on {
            self.restore_trees();
            return Ok(());
        }
        // Set in the running world, which is another one after every load.
        let Some(at) = world::tree_distances() else {
            self.trees = None;
            return Ok(());
        };
        let Some(now) = world::peek::<[f64; 2]>(at) else { return Ok(()) };
        let wanted = [far * 2. / 3., far];
        if now == wanted {
            return Ok(());
        }
        // The game writes these three pairs and nothing else. Anything else is a slider of ours.
        let own = [[-1., 500.], [500., 1000.], [1000., 1500.]].contains(&now);
        if own {
            self.trees = Some((at, now));
        }
        if self.trees.is_some_and(|(known, _)| known == at) {
            unsafe { (at as *mut [f64; 2]).write_volatile(wanted) };
        }
        Ok(())
    }
}

impl DrawDistanceTweak {
    fn off(&mut self) {
        let mut patches = self.patches.lock().unwrap();
        for row in &ROWS {
            (row.field)(&mut patches).on = false;
        }
        patches.apply();
    }

    /// Moving a slider switches it on, the button beside it gives the distance back to the game.
    fn sliders(&mut self, ui: &Ui) {
        use crate::menu::scaled;
        let mut patches = self.patches.lock().unwrap();
        let mut changed = false;
        for row in &ROWS {
            let distance = (row.field)(&mut patches);
            ui.text(row.name);
            ui.set_next_item_width(-scaled(ui, 90.));
            let format = if distance.on { "%u m" } else { row.off };
            changed |= ui
                .slider_config(format!("##{}", row.key), row.min, row.max)
                .display_format(format)
                .flags(SliderFlags::LOGARITHMIC | SliderFlags::NO_ROUND_TO_FORMAT)
                .build(&mut distance.metres)
                && {
                    distance.metres = distance.metres / 10 * 10;
                    distance.on = true;
                    true
                };
            if ui.is_item_hovered() {
                ui.tooltip_text(row.tooltip);
            }
            ui.same_line();
            ui.disabled(!distance.on, || {
                if ui.button(format!("Game's own##{}", row.key)) {
                    distance.on = false;
                    changed = true;
                }
            });
            ui.dummy([0., scaled(ui, 3.)]);
        }
        if changed {
            patches.apply();
        }
    }

    /// Set in the running world, which starts with the game's own again after every load.
    fn load_far(&mut self) {
        let wanted = self.patches.lock().unwrap().loaded;
        if !wanted.on {
            self.restore_loading();
            return;
        }
        let Some(at) = world::loading() else {
            self.loading = None;
            return;
        };
        let Some(now) = world::peek::<Loading>(at) else { return };
        let wanted = loading(wanted.metres);
        if now == wanted {
            return;
        }
        // Only ever over the game's own numbers or ours, and not on somebody else's server: it decides there.
        let ours = self.loading == Some(at);
        if (ours || now == loading(LOADED)) && world::guest() == Some(false) {
            self.loading = Some(at);
            unsafe { (at as *mut Loading).write_volatile(wanted) };
        }
    }

    fn restore_loading(&mut self) {
        if let Some(at) = self.loading.take() {
            if world::loading() == Some(at) {
                unsafe { (at as *mut Loading).write_volatile(loading(LOADED)) };
            }
        }
    }

    fn restore_trees(&mut self) {
        if let Some((at, before)) = self.trees.take() {
            if world::tree_distances() == Some(at) {
                unsafe { (at as *mut [f64; 2]).write_volatile(before) };
            }
        }
    }
}
