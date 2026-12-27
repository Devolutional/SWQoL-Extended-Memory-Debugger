use std::sync::OnceLock;

use anyhow::Context;
use memory_rs::generate_aob_pattern;
use retour::GenericDetour;

use super::{Defaults, InjectAt, MemoryRegionExt, Tweak, TweakConfig};

// (editor, definition, orientation, position, mirrored)
type SupportCheckFn = unsafe extern "system" fn(usize, usize, usize, usize, u8) -> u8;
static SUPPORT_CHECK: OnceLock<SupportCheckFn> = OnceLock::new();

unsafe extern "system" fn support_check_hook(a: usize, b: usize, c: usize, d: usize, e: u8) -> u8 {
    if let Some(next) = SUPPORT_CHECK.get() {
        next(a, b, c, d, e);
    }
    1
}

const SUPPORT_CHECK_DEFAULTS: Defaults<bool> = Defaults::new(true, false);
const MERGE_CHECK_DEFAULTS: Defaults<bool> = Defaults::new(true, false);

pub struct EditorPlacementTweak;

impl TweakConfig for EditorPlacementTweak {
    const CONFIG_ID: &'static str = "editor_placement_tweak";
}

impl Tweak for EditorPlacementTweak {
    fn new(builder: &mut super::TweakBuilder) -> anyhow::Result<Self>
    where
        Self: Sized,
    {
        builder.set_page(crate::menu::Page::Editor);

        // --- support check

        #[rustfmt::skip]
        let pattern =
            // The start of the function that determines if a component placement has support
            generate_aob_pattern![
                0x48, 0x89, 0x5c, 0x24, 0x18,            // MOV      [RSP + local_res18],RBX
                0x55,                                    // PUSH     RBP
                0x56,                                    // PUSH     RSI
                0x57,                                    // PUSH     RDI
                0x41, 0x56,                              // PUSH     R14
                0x41, 0x57,                              // PUSH     R15
                0x48, 0x81, 0xec, 0xb0, 0x00, 0x00, 0x00 // SUB      RSP,0xb0
            ];
        let address = builder
            .region
            .scan_aob_single(&pattern)
            .context("Error finding placement support check function")?;
        // The original wrote `return true` over the function. A detour does the same and still lets
        // other mods that hook it (such as Editor QOLs' Smart Piping) see every placement.
        let support_check_detour = unsafe {
            let detour = GenericDetour::new(
                std::mem::transmute::<usize, SupportCheckFn>(address),
                support_check_hook,
            )?;
            let _ = SUPPORT_CHECK
                .set(std::mem::transmute::<&(), SupportCheckFn>(detour.trampoline()));
            detour
        };

        builder
            .toggle("Disable Placement Support Check", SUPPORT_CHECK_DEFAULTS)
            .tooltip("Normally many parts (eg. pipes) need support on a side in order to place them.\nThis disables that check.")
            .config_key("disable_placement_support_check")
            .detour(support_check_detour, false)
            .build()?;

        // --- merge check

        #[rustfmt::skip]
        let disable_merge_check_inject = builder.injection(
            // The start of the function that determines if a merge is valid
            generate_aob_pattern![
                0x48, 0x8b, 0xc4,                        // MOV        RAX,RSP
                0x4c, 0x89, 0x40, 0x18,                  // MOV        qword ptr [RAX + local_res18],R8
                0x48, 0x89, 0x50, 0x10,                  // MOV        qword ptr [RAX + local_res10],RDX
                0x48, 0x89, 0x48, 0x08,                  // MOV        qword ptr [RAX + local_res8],RCX
                0x55,                                    // PUSH       RBP
                0x56,                                    // PUSH       RSI
                0x57,                                    // PUSH       RDI
                0x41, 0x54,                              // PUSH       R12
                0x48, 0x81, 0xec, 0xf8, 0x00, 0x00, 0x00 // SUB        RSP,0xf8
            ],
            // basically just early exit `return true`
            vec![
                0xB0, 0x01, // MOV  al,01
                0xC3, // RET
            ],
            InjectAt::Start,
        ).context("Error finding merge check function")?;

        builder
            .toggle("Disable Merge Check", MERGE_CHECK_DEFAULTS)
            .tooltip("Normally two subgrids must be touching in order to merge them.\nThis disables that check.")
            .config_key("disable_merge_check")
            .injection(disable_merge_check_inject, false)
            .build()?;

        Ok(Self)
    }
}
