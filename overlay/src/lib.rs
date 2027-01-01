#![warn(clippy::pedantic)]
#![allow(clippy::missing_errors_doc)]
#![allow(clippy::unreadable_literal)]

#[allow(clippy::module_name_repetitions)]
mod link;
pub mod menu;
pub mod pristine;
pub mod tweaks;
pub mod types;

use std::collections::{BTreeMap, HashMap};
use std::sync::atomic::{AtomicBool, Ordering};
use std::time::{Duration, Instant};

use figment::providers::{Format, Toml};
use figment::Figment;
use hooks::opengl3::ImguiOpenGl3Hooks;
use hudhook::tracing::{error, trace};
use hudhook::{eject, hooks, imgui, windows, Hudhook, ImguiRenderLoop, MessageFilter, RenderContext};
use imgui::{Context, Io, Key, Ui};
use menu::{Menu, Page};
use memory_rs::internal::memory_region::MemoryRegion;
use memory_rs::internal::process_info::ProcessInfo;
use pristine::PatchedByOther;
use tweaks::dev_mode::DevModeTweak;
use tweaks::draw_distance::DrawDistanceTweak;
use tweaks::editor_camera_speed::EditorCameraSpeedTweak;
use tweaks::editor_placement::EditorPlacementTweak;
use tweaks::editor_show_hidden::ShowHiddenComponents;
use tweaks::editor_tools::EditorToolsTweak;
use tweaks::fast_loading_animations::FastLoadingAnimationsTweak;
use tweaks::fullscreen::FullscreenTweak;
use tweaks::map_lag::MapLagTweak;
use tweaks::microcontroller_size::MicrocontrollerSizeTweak;
use tweaks::multithreaded_loading::MultithreadedLoadingTweak;
use tweaks::physics::PhysicsTweak;
use tweaks::property_editor::PropertyEditorTweak;
use tweaks::transform_edit::TransformEditTweak;
use tweaks::{Tweak, TweakConfig, TweakWrapper};
use windows::Win32::Foundation::{BOOL, HINSTANCE, TRUE};
use windows::Win32::System::SystemServices::DLL_PROCESS_ATTACH;

/// Shown in the menu. Raise it with every release, so it is clear which DLL is loaded.
const EDITOR_TOOLS_VERSION: &str = "Editor Tools 2.5";
const CONFIG_FILE: &str = "swEditorOverlay.toml";

// Prevent re-entrant eject requests while cleanup and hook draining are in progress.
static EJECTING: AtomicBool = AtomicBool::new(false);

#[allow(clippy::missing_safety_doc)]
#[allow(non_snake_case)]
#[no_mangle]
pub unsafe extern "stdcall" fn DllMain(
    hmodule: HINSTANCE,
    reason: u32,
    _: *mut std::ffi::c_void,
) -> BOOL {
    if reason == DLL_PROCESS_ATTACH {
        trace!("DllMain()");
        std::thread::spawn(move || {
            // alloc_console().unwrap();

            #[cfg(feature = "selftest")]
            if tweaks::editor_tools::selftest::run() {
                return;
            }

            println!("Spawned thread");

            std::panic::set_hook(Box::new(|panic_info| {
                if let Some(str) = panic_info.payload().downcast_ref::<&str>() {
                    println!("panic occurred: {str:?}");
                } else {
                    println!("panic occurred");
                }
            }));

            if let Err(e) = Hudhook::builder()
                .with::<ImguiOpenGl3Hooks>(MainHud::new())
                .with_hmodule(hmodule)
                .build()
                .apply()
            {
                error!("Couldn't apply hooks: {e:?}");
                eject();
            }
        });
    }

    // DllMain must return TRUE explicitly. Without a return type the loader reads whatever is
    // left in RAX, and if its low byte is 0 the load is treated as failed: the DLL gets unloaded
    // right away and the thread spawned above starts in unmapped memory and crashes the game.
    TRUE
}

/// Hooks the self test's own OpenGL window.
#[cfg(feature = "selftest")]
pub(crate) fn overlay_for_selftest(region: &MemoryRegion) {
    if let Err(e) = Hudhook::builder()
        .with::<ImguiOpenGl3Hooks>(MainHud::editor_tools_only(region))
        .build()
        .apply()
    {
        println!("Couldn't apply hooks: {e:?}");
    }
}

struct MainHud {
    version_string: String,
    simple_version_string: String,
    show: bool,
    tweaks: Vec<(TweakWrapper, &'static str)>,
    errors: HashMap<String, Vec<anyhow::Error>>,
    /// Tweaks another mod already covers.
    skipped: Vec<String>,
    last_frame: Option<Instant>,
    published: Option<Instant>,
    menu: Menu,
    eject: bool,
    /// Answer to the last press of a button, and when.
    said: Option<(String, Instant)>,
}

impl MainHud {
    fn new() -> Self {
        let simple_version_string = format!(
            "{}{}",
            env!("CARGO_PKG_VERSION"),
            option_env!("SHA").map_or_else(String::new, |sha| format!(" ({sha})"))
        );
        let mut this = Self {
            version_string: format!("swQolSuite v{simple_version_string}"),
            simple_version_string,
            show: true,
            tweaks: vec![],
            errors: HashMap::new(),
            skipped: vec![],
            last_frame: None,
            published: None,
            menu: Menu { page: Page::World, picked: false, save: false },
            eject: false,
            said: None,
        };

        link::open();
        match ProcessInfo::new(Some("stormworks64.exe")) {
            Ok(process) => {
                this.add_tweak::<EditorCameraSpeedTweak>(&process.region);
                this.add_tweak::<EditorPlacementTweak>(&process.region);
                this.add_tweak::<MicrocontrollerSizeTweak>(&process.region);
                this.add_tweak::<PropertyEditorTweak>(&process.region);
                this.add_tweak::<ShowHiddenComponents>(&process.region);
                this.add_tweak::<MapLagTweak>(&process.region);
                this.add_tweak::<FastLoadingAnimationsTweak>(&process.region);
                this.add_tweak::<MultithreadedLoadingTweak>(&process.region);
                this.add_tweak::<FullscreenTweak>(&process.region);
                this.add_tweak::<DevModeTweak>(&process.region);
                this.add_tweak::<TransformEditTweak>(&process.region);
                // Shares the editor hooks of TransformEditTweak, so it has to come after it.
                this.add_tweak::<EditorToolsTweak>(&process.region);
                this.add_tweak::<DrawDistanceTweak>(&process.region);
                this.add_tweak::<PhysicsTweak>(&process.region);
            },
            Err(err) => this.errors.entry("Process".to_owned()).or_default().push(err),
        }

        pristine::release();
        if let Some(reason) = pristine::failure() {
            this.errors.entry("Game file".to_owned()).or_default().push(anyhow::anyhow!(
                "Could not read a clean copy of the game's code, so mods that change the same code will conflict: {reason}"
            ));
        }

        if let Err(e) = this.load_config() {
            this.errors.entry("Config".to_owned()).or_default().push(e);
        }

        this
    }

    /// Only the Editor Tools, for the self test.
    #[cfg(feature = "selftest")]
    fn editor_tools_only(region: &MemoryRegion) -> Self {
        let mut this = Self {
            version_string: "Editor Tools self test".to_owned(),
            simple_version_string: String::new(),
            show: true,
            tweaks: vec![],
            errors: HashMap::new(),
            skipped: vec![],
            last_frame: None,
            published: None,
            menu: Menu { page: Page::World, picked: false, save: false },
            eject: false,
            said: None,
        };
        link::open();
        this.add_tweak::<EditorToolsTweak>(region);
        // All the others work on a copy of the client that never runs, so that their pages can be looked at.
        if let Some(client) = tweaks::editor_tools::selftest::client() {
            let region = &client;
            this.add_tweak::<EditorCameraSpeedTweak>(region);
            this.add_tweak::<EditorPlacementTweak>(region);
            this.add_tweak::<MicrocontrollerSizeTweak>(region);
            this.add_tweak::<PropertyEditorTweak>(region);
            this.add_tweak::<ShowHiddenComponents>(region);
            this.add_tweak::<MapLagTweak>(region);
            this.add_tweak::<FastLoadingAnimationsTweak>(region);
            this.add_tweak::<MultithreadedLoadingTweak>(region);
            this.add_tweak::<FullscreenTweak>(region);
            this.add_tweak::<DevModeTweak>(region);
            this.add_tweak::<DrawDistanceTweak>(region);
        }
        // Works in the server too.
        this.add_tweak::<PhysicsTweak>(region);
        this
    }

    fn add_tweak<T: Tweak + TweakConfig + Send + Sync + 'static>(&mut self, region: &MemoryRegion) {
        let tw = TweakWrapper::new::<T>(region);
        match tw {
            Ok(tw) => {
                self.tweaks.push((tw, T::CONFIG_ID));
            },
            Err(e) if e.downcast_ref::<PatchedByOther>().is_some() => {
                let name = T::CONFIG_ID.trim_end_matches("_tweak").replace('_', " ");
                self.skipped.push(format!("Off, another mod changed the same code of the game: {name}"));
            },
            Err(e) => self.errors.entry(T::CONFIG_ID.to_owned()).or_default().push(e),
        }
    }

    fn load_config(&mut self) -> anyhow::Result<()> {
        let figment = Figment::new()
            .merge(Toml::file("swQolSuite.toml")) // settings of the original mod, if it was used
            .merge(Toml::file(CONFIG_FILE));

        for (tw, id) in &mut self.tweaks {
            let config = figment.find_value(id).ok();
            if let Some(config) = config {
                let config = config.deserialize()?;
                tw.load_config(&config)?;
            }
        }

        Ok(())
    }

    fn save_config(&mut self) -> anyhow::Result<()> {
        let mut map = BTreeMap::new();

        map.insert(
            "swQolSuite",
            std::iter::once((
                "version".to_owned(),
                toml::Value::try_from(self.simple_version_string.clone())?,
            ))
            .collect(),
        );

        for (tw, id) in &mut self.tweaks {
            let saved = tw.save_config()?;
            if !saved.is_empty() {
                map.insert(id, saved);
            }
        }

        let toml_string = toml::to_string_pretty(&map)?;
        std::fs::write(CONFIG_FILE, &toml_string)?;

        Ok(())
    }

    /// Settings the debugger shows and changes.
    fn serve(&mut self) {
        link::frame(&mut self.last_frame);
        let mut changed = false;
        if let Some((index, value)) = link::request() {
            if index == link::UNLOAD {
                self.eject = true;
            } else if index == link::SAVE {
                if let Err(e) = self.save_config() {
                    self.errors.entry("Config".to_owned()).or_default().push(e);
                }
            } else if let Some((id, key)) = link::SETTINGS.get(index as usize) {
                if let Some((tw, _)) = self.tweaks.iter_mut().find(|(_, own)| own == id) {
                    let whole = tw.save_config().ok().and_then(|own| own.get(*key).cloned());
                    #[allow(clippy::cast_possible_truncation)]
                    let value = match whole {
                        Some(toml::Value::Boolean(_)) => toml::Value::Boolean(value > 0.5),
                        _ => toml::Value::Integer(value.round() as i64),
                    };
                    let table = std::iter::once(((*key).to_owned(), value)).collect();
                    if let Err(e) = tw.load_config(&table) {
                        self.errors.entry(tw.title().to_owned()).or_default().push(e);
                    }
                }
            }
            link::done();
            changed = true;
        }
        if !changed && self.published.is_some_and(|last| last.elapsed() < Duration::from_millis(200)) {
            return;
        }
        self.published = Some(Instant::now());
        let mut tables: HashMap<&str, toml::value::Table> = HashMap::new();
        for (tw, id) in &mut self.tweaks {
            if link::SETTINGS.iter().any(|(own, _)| own == id) {
                tables.insert(id, tw.save_config().unwrap_or_default());
            }
        }
        for (index, (id, key)) in link::SETTINGS.iter().enumerate() {
            #[allow(clippy::cast_precision_loss)]
            let value = tables.get(id).and_then(|table| table.get(*key)).and_then(|value| match value {
                toml::Value::Boolean(on) => Some(f32::from(u8::from(*on))),
                toml::Value::Integer(number) => Some(*number as f32),
                _ => None,
            });
            link::publish(index, value);
        }
        let mut note = self.version();
        for (title, errors) in &self.errors {
            if let Some(error) = errors.first() {
                note.push_str(&format!("\n{title}: {error}"));
            }
        }
        for skipped in &self.skipped {
            note.push('\n');
            note.push_str(skipped);
        }
        // Cut at a whole character.
        let end = (0..=note.len().min(440)).rev().find(|&end| note.is_char_boundary(end)).unwrap_or(0);
        link::note(&note[..end]);
    }

    fn version(&self) -> String {
        format!("{}, {EDITOR_TOOLS_VERSION}", self.version_string)
    }

    fn uninit(&mut self) {
        if EJECTING.swap(true, Ordering::AcqRel) {
            return;
        }

        let mut ok = true;

        // Restore custom tweak state first. Keep wrappers alive: their settings
        // own detours and trampolines until hudhook has completed its drain.
        for (tw, _) in &mut self.tweaks {
            if let Err(e) = tw.uninit() {
                self.errors.entry(tw.title().to_owned()).or_default().push(e);
                ok = false;
            }
        }

        // Disable setting-owned injections and detours without dropping them.
        for (tw, _) in &mut self.tweaks {
            if let Err(e) = tw.reset_to_vanilla() {
                self.errors.entry(tw.title().to_owned()).or_default().push(e);
                ok = false;
            }
        }

        if ok {
            link::close();
            // Drain calls into game-thread detours/injections before hudhook starts
            // disabling its render hook and performing its own trampoline drain.
            std::thread::spawn(|| {
                std::thread::sleep(std::time::Duration::from_millis(200));
                eject();
            });
        } else {
            // Do not unload after a failed cleanup; surface the error and allow retry.
            EJECTING.store(false, Ordering::Release);
            self.show = true;
        }
    }
}

impl MainHud {
    /// How to get the menu back, in the corner while it is hidden.
    fn hint(&self, ui: &Ui) {
        let text = if self.errors.is_empty() { "[~]" } else { "[~]  something did not work" };
        let size = ui.calc_text_size(text);
        let [width, height] = ui.io().display_size;
        ui.get_background_draw_list().add_text(
            [width - size[0] - 6., height - size[1] - 4.],
            [0.8, 0.8, 0.8, 0.4],
            text,
        );
    }

    fn save(&mut self) {
        let text = match self.save_config() {
            Ok(()) => "Saved".to_owned(),
            Err(e) => {
                let text = format!("Not saved: {e}");
                self.errors.entry("Config".to_owned()).or_default().push(e);
                text
            },
        };
        self.said = Some((text, Instant::now()));
    }

    fn page(&mut self, ui: &Ui, page: Page) {
        if let Some((text, _)) = self.said.as_ref().filter(|(_, at)| at.elapsed() < Duration::from_secs(4)) {
            ui.text_colored([0.6, 0.95, 0.6, 1.], text);
        }
        match page {
            Page::Settings => self.settings_page(ui),
            Page::Problems => self.problems_page(ui),
            _ => {
                let mut empty = true;
                for index in 0..self.tweaks.len() {
                    let (tw, _) = &mut self.tweaks[index];
                    match tw.page(ui, page) {
                        Ok(drawn) => empty &= !drawn,
                        Err(e) => {
                            let title = tw.title().to_owned();
                            self.errors.entry(title).or_default().push(e);
                        },
                    }
                }
                if empty {
                    ui.text_wrapped("Nothing here works with this version of the game. The Problems page says why.");
                }
            },
        }
    }

    fn settings_page(&mut self, ui: &Ui) {
        ui.text_disabled(&self.version_string);
        ui.text_disabled(EDITOR_TOOLS_VERSION);
        ui.text("~ shows and hides this menu.");
        menu::heading(ui, "All settings");
        if ui.button("Save") {
            self.save();
        }
        ui.same_line();
        if ui.button("Load the saved ones") {
            if let Err(e) = self.load_config() {
                self.errors.entry("Config".to_owned()).or_default().push(e);
            }
        }
        for (label, tip, original) in [
            ("Back to the overlay's defaults", "Everything as it is after the first start of the overlay.", false),
            ("Back to the unchanged game", "Switches every change off.", true),
        ] {
            if ui.button(label) {
                for (tw, _) in &mut self.tweaks {
                    let result = if original { tw.reset_to_vanilla() } else { tw.reset_to_default() };
                    if let Err(e) = result {
                        self.errors.entry(tw.title().to_owned()).or_default().push(e);
                    }
                }
            }
            if ui.is_item_hovered() {
                ui.tooltip_text(tip);
            }
        }
        menu::heading(ui, "Overlay");
        for (tw, _) in &mut self.tweaks {
            if let Err(e) = tw.page(ui, Page::Settings) {
                self.errors.entry(tw.title().to_owned()).or_default().push(e);
            }
        }
        if ui.button("Unload the overlay") {
            self.eject = true;
        }
        if ui.is_item_hovered() {
            ui.tooltip_text("Takes everything back out of the game. SWQoL + Memory Live Editor can load it again.");
        }
        if !self.skipped.is_empty() {
            menu::heading(ui, "Left to other mods");
            for note in &self.skipped {
                ui.text_wrapped(note);
            }
        }
    }

    fn problems_page(&mut self, ui: &Ui) {
        if self.errors.is_empty() {
            ui.text_disabled("None.");
            return;
        }
        for (title, errors) in &self.errors {
            menu::heading(ui, &title.trim_end_matches("_tweak").replace('_', " "));
            for error in errors {
                ui.text_wrapped(format!("{error:#}"));
            }
        }
        ui.spacing();
        if ui.button("Clear") {
            self.errors.clear();
        }
    }
}

impl ImguiRenderLoop for MainHud {
    fn initialize<'a>(&'a mut self, ctx: &mut Context, _render_context: &'a mut dyn RenderContext) {
        menu::style(ctx);
    }

    #[allow(clippy::too_many_lines)]
    fn render(&mut self, ui: &mut Ui) {
        if EJECTING.load(Ordering::Acquire) {
            return;
        }
        self.serve();
        if self.eject {
            self.eject = false;
            self.uninit();
            return;
        }
        if ui.is_key_pressed_no_repeat(Key::GraveAccent) {
            self.show = !self.show;
        }

        for (tw, _) in &mut self.tweaks {
            if let Err(e) = tw.constant_render(ui) {
                self.errors.entry(tw.title().to_owned()).or_default().push(e);
                self.show = true;
            }
        }

        if !self.show {
            self.hint(ui);
            return;
        }

        let editor = tweaks::editor_tools::in_editor();
        let problems = self.errors.values().map(Vec::len).sum();
        let mut menu = Menu { ..self.menu };
        menu.draw(ui, editor, problems, |page| self.page(ui, page));
        if menu.save {
            self.save();
        }
        self.menu = menu;
        if self.eject {
            self.eject = false;
            self.uninit();
        }
    }

    fn message_filter(&self, io: &Io) -> MessageFilter {
        if !EJECTING.load(Ordering::Acquire)
            && self.show
            && (io.want_capture_keyboard || io.want_capture_mouse)
        {
            return MessageFilter::InputKeyboard | MessageFilter::InputMouse;
        }

        MessageFilter::empty()
    }
}
