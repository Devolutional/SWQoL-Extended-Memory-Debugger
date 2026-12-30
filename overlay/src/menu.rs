//! The one window of the overlay: a list of pages on the left, the chosen page on the right.

use hudhook::imgui::{Condition, Context, FontConfig, FontGlyphRanges, FontSource, StyleColor, StyleVar, Ui};
use std::sync::atomic::{AtomicU32, Ordering};
use winapi::um::winuser::{GetSystemMetrics, SM_CYSCREEN};

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Page {
    Vehicle,
    Selected,
    Components,
    Paint,
    Flight,
    Radars,
    World,
    DrawDistance,
    Physics,
    Editor,
    Loading,
    Display,
    Experimental,
    Settings,
    Problems,
}

/// Heading, pages with their names.
const GROUPS: [(&str, &[(Page, &str)]); 4] = [
    ("Vehicle editor", &[
        (Page::Vehicle, "Vehicle"),
        (Page::Selected, "Selected part"),
        (Page::Components, "All parts"),
        (Page::Paint, "Paint"),
        (Page::Flight, "Flight"),
        (Page::Radars, "Radars"),
    ]),
    ("In the world", &[
        (Page::World, "Radars and weapons"),
        (Page::DrawDistance, "Draw distance"),
        (Page::Physics, "Physics"),
    ]),
    ("Game", &[
        (Page::Editor, "Editor options"),
        (Page::Loading, "Loading and maps"),
        (Page::Display, "Window"),
        (Page::Experimental, "Experimental"),
    ]),
    ("Overlay", &[(Page::Settings, "Settings"), (Page::Problems, "Problems")]),
];

impl Page {
    /// Pages that need an open vehicle editor.
    pub fn in_editor(self) -> bool {
        matches!(
            self,
            Page::Vehicle | Page::Selected | Page::Components | Page::Paint | Page::Flight | Page::Radars
        )
    }

    pub fn name(self) -> &'static str {
        GROUPS
            .iter()
            .flat_map(|(_, pages)| pages.iter())
            .find(|(page, _)| *page == self)
            .map_or("", |(_, name)| name)
    }

    fn about(self) -> &'static str {
        match self {
            Page::Vehicle => "The vehicle in the editor, and what is drawn on it.",
            Page::Selected => "Hold Ctrl and press 'Camera Set Origin' over a part to select it.",
            Page::Components => "Click a part to select it.",
            Page::Paint => "Colors of the whole vehicle and of the selected part.",
            Page::Flight => "Mass, fluids and lift in level flight.",
            Page::Radars => "What each radar of this vehicle covers.",
            Page::World => "Drawn on spawned vehicles while you play.",
            Page::Physics => "Less work for the physics engine in busy worlds.",
            Page::DrawDistance => "Moving a slider changes the game at once.",
            Page::Editor => "How the game's vehicle editor behaves.",
            Page::Loading => "Shorter waits.",
            Page::Display => "The game's window.",
            Page::Experimental => "May crash the game. Save first.",
            Page::Settings => "",
            Page::Problems => "What did not work, and why.",
        }
    }
}

static FONT: AtomicU32 = AtomicU32::new(13);

/// Height of a line of text in pixels.
#[allow(clippy::cast_precision_loss)]
pub fn font() -> f32 {
    FONT.load(Ordering::Relaxed) as f32
}

/// Widths in the pages were chosen for a font of 13 pixels.
pub fn scaled(ui: &Ui, width: f32) -> f32 {
    width * ui.current_font_size() / 13.
}

/// A heading inside a page.
pub fn heading(ui: &Ui, text: &str) {
    ui.dummy([0., scaled(ui, 4.)]);
    ui.text_colored([0.55, 0.76, 1., 1.], text);
    ui.separator();
}

/// Font and colors, once, before the first frame.
pub fn style(ctx: &mut Context) {
    #[allow(clippy::cast_precision_loss)]
    let size = (unsafe { GetSystemMetrics(SM_CYSCREEN) } as f32 / 1080. * 17.).clamp(15., 34.).round();
    let windows = std::env::var("WINDIR").unwrap_or_else(|_| "C:\\Windows".to_owned());
    let data = ["segoeui.ttf", "tahoma.ttf", "arial.ttf"]
        .iter()
        .find_map(|file| std::fs::read(format!("{windows}\\Fonts\\{file}")).ok());
    if let Some(data) = data {
        #[allow(clippy::cast_possible_truncation, clippy::cast_sign_loss)]
        FONT.store(size as u32, Ordering::Relaxed);
        ctx.fonts().add_font(&[FontSource::TtfData {
            data: &data,
            size_pixels: size,
            config: Some(FontConfig { glyph_ranges: FontGlyphRanges::default(), ..FontConfig::default() }),
        }]);
    }
    let style = ctx.style_mut();
    style.window_padding = [10., 7.];
    style.window_rounding = 8.;
    style.child_rounding = 0.;
    style.popup_rounding = 6.;
    style.frame_rounding = 5.;
    style.grab_rounding = 4.;
    style.scrollbar_rounding = 6.;
    style.scrollbar_size = 12.;
    style.window_border_size = 1.;
    style.frame_padding = [8., 4.];
    style.item_spacing = [8., 6.];
    for (color, value) in [
        (StyleColor::Text, [0.90, 0.92, 0.94, 1.]),
        (StyleColor::TextDisabled, [0.56, 0.60, 0.65, 1.]),
        (StyleColor::WindowBg, [0.063, 0.071, 0.086, 0.96]),
        (StyleColor::ChildBg, [0., 0., 0., 0.]),
        (StyleColor::PopupBg, [0.09, 0.10, 0.12, 0.98]),
        (StyleColor::Border, [0.20, 0.23, 0.27, 1.]),
        (StyleColor::FrameBg, [0.14, 0.16, 0.19, 1.]),
        (StyleColor::FrameBgHovered, [0.18, 0.21, 0.26, 1.]),
        (StyleColor::FrameBgActive, [0.21, 0.26, 0.33, 1.]),
        (StyleColor::TitleBg, [0.043, 0.047, 0.059, 1.]),
        (StyleColor::TitleBgActive, [0.043, 0.047, 0.059, 1.]),
        (StyleColor::TitleBgCollapsed, [0.043, 0.047, 0.059, 0.9]),
        (StyleColor::Button, [0.15, 0.22, 0.31, 1.]),
        (StyleColor::ButtonHovered, [0.20, 0.32, 0.46, 1.]),
        (StyleColor::ButtonActive, [0.25, 0.41, 0.60, 1.]),
        (StyleColor::Header, [0.16, 0.25, 0.36, 1.]),
        (StyleColor::HeaderHovered, [0.18, 0.28, 0.40, 1.]),
        (StyleColor::HeaderActive, [0.22, 0.35, 0.51, 1.]),
        (StyleColor::CheckMark, [0.43, 0.69, 1., 1.]),
        (StyleColor::SliderGrab, [0.35, 0.58, 0.88, 1.]),
        (StyleColor::SliderGrabActive, [0.43, 0.69, 1., 1.]),
        (StyleColor::Separator, [0.18, 0.21, 0.25, 1.]),
        (StyleColor::ScrollbarBg, [0., 0., 0., 0.]),
        (StyleColor::ScrollbarGrab, [0.24, 0.28, 0.33, 1.]),
        (StyleColor::TableHeaderBg, [0.10, 0.12, 0.14, 1.]),
        (StyleColor::TableRowBgAlt, [1., 1., 1., 0.025]),
        (StyleColor::TableBorderLight, [0.17, 0.20, 0.24, 1.]),
        (StyleColor::TableBorderStrong, [0.17, 0.20, 0.24, 1.]),
    ] {
        style[color] = value;
    }
}

pub struct Menu {
    pub page: Page,
    /// The player picked the page. Until then it follows where the player is.
    pub picked: bool,
    /// Set for one frame by the button under the list.
    pub save: bool,
}

impl Menu {
    /// Draws the window and calls `body` inside the page.
    pub fn draw(&mut self, ui: &Ui, editor: bool, problems: usize, mut body: impl FnMut(Page)) {
        self.save = false;
        if !self.picked {
            self.page = if editor { Page::Vehicle } else { Page::World };
        }
        let em = ui.current_font_size();
        let [width, height] = ui.io().display_size;
        // Only for the window itself, not for tooltips and lists that open from it.
        let padding = ui.push_style_var(StyleVar::WindowPadding([0., 0.]));
        let window = ui
            .window("SWQoL + Memory Live Editor  [~ hides it]###menu")
            .no_nav()
            .collapsible(true)
            .position([em * 2., em * 3.], Condition::FirstUseEver)
            .size([(em * 44.).min(width * 0.9), (em * 38.).min(height * 0.9)], Condition::FirstUseEver)
            .size_constraints([em * 30., em * 16.], [width, height])
            .begin();
        padding.pop();
        let Some(_window) = window else { return };
        let dark = ui.push_style_color(StyleColor::ChildBg, [0.043, 0.047, 0.059, 1.]);
        ui.child_window("pages").size([em * 11.5, 0.]).build(|| self.pages(ui, editor, problems));
        dark.end();
        ui.same_line_with_spacing(0., em);
        ui.child_window(format!("page{:?}", self.page)).size([-em * 0.6, 0.]).build(|| {
            ui.dummy([0., em * 0.35]);
            ui.set_window_font_scale(1.25);
            ui.text(self.page.name());
            ui.set_window_font_scale(1.);
            if !self.page.about().is_empty() {
                let dim = ui.push_style_color(StyleColor::Text, ui.style_color(StyleColor::TextDisabled));
                ui.text_wrapped(self.page.about());
                dim.end();
            }
            ui.dummy([0., em * 0.2]);
            body(self.page);
            ui.dummy([0., em * 0.5]);
        });
    }

    fn pages(&mut self, ui: &Ui, editor: bool, problems: usize) {
        let em = ui.current_font_size();
        ui.dummy([0., em * 0.1]);
        for (heading, pages) in GROUPS {
            ui.dummy([0., em * 0.15]);
            ui.set_cursor_pos([em * 0.8, ui.cursor_pos()[1]]);
            ui.text_disabled(heading);
            for &(page, name) in pages {
                if page == Page::Problems && problems == 0 && self.page != page {
                    continue;
                }
                let color = match page {
                    Page::Problems if problems > 0 => [1., 0.5, 0.45, 1.],
                    _ if page.in_editor() && !editor => [0.45, 0.48, 0.52, 1.],
                    _ => [0.88, 0.90, 0.93, 1.],
                };
                let text = ui.push_style_color(StyleColor::Text, color);
                let label = if page == Page::Problems && problems > 0 { format!("{name} ({problems})") } else { name.to_owned() };
                let y = ui.cursor_pos()[1];
                if ui
                    .selectable_config(format!("##{name}"))
                    .selected(self.page == page)
                    .size([0., em * 1.35])
                    .build()
                {
                    self.page = page;
                    self.picked = true;
                }
                let next = ui.cursor_pos();
                ui.set_cursor_pos([em * 1.3, y + em * 0.17]);
                ui.text(label);
                ui.set_cursor_pos(next);
                text.end();
            }
        }
        ui.dummy([0., em * 0.4]);
        ui.set_cursor_pos([em * 0.8, ui.cursor_pos()[1]]);
        self.save = ui.button_with_size("Save settings", [em * 9.9, 0.]);
        if ui.is_item_hovered() {
            ui.tooltip_text(format!("Keeps everything for the next start.\n{}, next to the game's exe", crate::CONFIG_FILE));
        }
    }
}
