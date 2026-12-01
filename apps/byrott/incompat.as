// BYR.SWF on the ByroTT 4.0 CD: on FlashOS it only says it cannot run there.
// Copyright (c) 2026 FlashOS. All rights reserved.  Font: GNU Unifont (OFL).
var W = 1024, H = 768;
function box(mc, x, y, w, h, c) {
    mc.beginFill(c, 100);
    mc.moveTo(x, y); mc.lineTo(x + w, y); mc.lineTo(x + w, y + h); mc.lineTo(x, y + h); mc.lineTo(x, y);
    mc.endFill();
}
function label(name, depth, y, text, size) {
    _root.createTextField(name, depth, 0, y, W, size * 2 + 8);
    var t = _root[name];
    t.embedFonts = true; t.selectable = false; t.multiline = true;
    var f = new TextFormat();
    f.font = "Unifont"; f.size = size; f.color = 0xFFFFFF; f.align = "center";
    t.setNewTextFormat(f);
    t.text = text;
}
box(_root.createEmptyMovieClip("bg", 1), 0, 0, W, H, 0xC00000);
label("a", 2, 300, "This OS is not compatible with FlashOS", 32);
label("b", 3, 380, "ByroTT 4.0 - Mirage runs on its own: start the computer from this CD.", 16);
label("c", 4, 640, "Press any key", 16);
var k = {};
k.onKeyDown = function () { if (typeof(FlashOS) != "undefined" && FlashOS.exit) FlashOS.exit(); };
Key.addListener(k);
