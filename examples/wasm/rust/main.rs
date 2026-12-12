#![no_std]
#![no_main]

use core::panic::PanicInfo;

#[link(wasm_import_module = "inkade_v1")]
extern "C" {
    fn ink_gfx_clear(color: u32);
    fn ink_disp_request_update(mode: u32);
}

#[panic_handler]
fn panic(_: &PanicInfo) -> ! { core::arch::wasm32::unreachable() }

#[no_mangle]
pub extern "C" fn ink_init() {}
#[no_mangle]
pub extern "C" fn ink_update(_: u32) {}
#[no_mangle]
pub extern "C" fn ink_draw() { unsafe { ink_gfx_clear(10) } }
#[no_mangle]
pub extern "C" fn ink_on_button(_: u32, pressed: u32, _: u32) {
    if pressed != 0 { unsafe { ink_disp_request_update(0) } }
}
