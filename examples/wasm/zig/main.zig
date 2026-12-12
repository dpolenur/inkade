extern "inkade_v1" fn ink_gfx_clear(color: u32) void;
extern "inkade_v1" fn ink_disp_request_update(mode: u32) void;

export fn ink_init() void {}
export fn ink_update(_: u32) void {}
export fn ink_draw() void { ink_gfx_clear(10); }
export fn ink_on_button(_: u32, pressed: u32, _: u32) void {
    if (pressed != 0) ink_disp_request_update(0);
}
