// ByroTT 4.0 CLI programs: this SWF plays a program written in the CLI
// (color, text, rect, circle, beep, wait, key, clear). The CLI's "export"
// puts the program in the variable prog, in front of this code.
// Copyright (c) 2026 FlashOS. All rights reserved.  Font: GNU Unifont (OFL).

var W = 1024, H = 768;
var NAMES = {black: 0x000000, white: 0xFFFFFF, red: 0xE02020, green: 0x20B040, blue: 0x0046C8, yellow: 0xFFE600,
             orange: 0xFF8C1A, purple: 0x8030C0, pink: 0xFF80C0, cyan: 0x00E0E8, magenta: 0xE020E0,
             gray: 0x808080, grey: 0x808080, brown: 0x8B5A2B, sand: 0xD8BC8C};
var lines = (typeof(prog) == "string" ? prog : "").split("\n");
var pc = 0, waitUntil = 0, waitKey = false, depth = 10;
var layer = _root.createEmptyMovieClip("layer", 2);

function box(mc, x, y, w, h, c) {
    mc.beginFill(c, 100);
    mc.moveTo(x, y); mc.lineTo(x + w, y); mc.lineTo(x + w, y + h); mc.lineTo(x, y + h); mc.lineTo(x, y);
    mc.endFill();
}
function colorOf(s) {
    if (s == undefined || s == "") return 0xFFFFFF;
    var l = s.toLowerCase();
    if (NAMES[l] != undefined) return NAMES[l];
    if (l.charAt(0) == "#") return parseInt(l.substr(1), 16);
    if (l.substr(0, 2) == "0x") return parseInt(l.substr(2), 16);
    return 0xFFFFFF;
}
// words, and one "quoted text"
function words(s) {
    var out = [], i = 0;
    while (i < s.length) {
        while (i < s.length && s.charAt(i) == " ") i++;
        if (i >= s.length) break;
        var j;
        if (s.charAt(i) == "\"") { j = s.indexOf("\"", i + 1); if (j < 0) j = s.length; out.push(s.substring(i + 1, j)); i = j + 1; }
        else { j = s.indexOf(" ", i); if (j < 0) j = s.length; out.push(s.substring(i, j)); i = j; }
    }
    return out;
}
function noteFreq(s) {
    var c = s.charAt(0).toUpperCase(), semi = {A: 9, B: 11, C: 0, D: 2, E: 4, F: 5, G: 7};
    if (semi[c] == undefined) return Number(s);
    var k = semi[c], p = 1;
    if (s.charAt(1) == "#") { k++; p = 2; } else if (s.charAt(1) == "b") { k--; p = 2; }
    var oct = s.length > p ? Number(s.substr(p)) : 4;
    return Math.round(440 * Math.pow(2, ((oct - 4) * 12 + k - 9) / 12));
}
function clearAll(c) {
    layer.removeMovieClip();
    layer = _root.createEmptyMovieClip("layer", 2);
    box(layer, 0, 0, W, H, c);
}
// runs commands until one has to wait
function step() {
    while (pc < lines.length) {
        var w = words(lines[pc]);
        pc++;
        if (w.length == 0) continue;
        var k = w[0].toLowerCase();
        if (k == "color") clearAll(colorOf(w[1]));
        else if (k == "clear") clearAll(0x000000);
        else if (k == "text") {
            var n = "t" + depth;
            layer.createTextField(n, depth++, Number(w[1]), Number(w[2]) - 2, W, 40);
            var t = layer[n];
            t.embedFonts = true;
            t.selectable = false;
            var f = new TextFormat();
            f.font = "Unifont"; f.size = 32; f.color = colorOf(w[4]);
            t.setNewTextFormat(f);
            t.text = w[3];
        } else if (k == "rect") {
            var r = layer.createEmptyMovieClip("r" + depth, depth++);
            box(r, Number(w[1]), Number(w[2]), Number(w[3]), Number(w[4]), colorOf(w[5]));
        } else if (k == "circle") {
            var c = layer.createEmptyMovieClip("c" + depth, depth++), cx = Number(w[1]), cy = Number(w[2]), rr = Number(w[3]);
            c.beginFill(colorOf(w[4]), 100);
            c.moveTo(cx + rr, cy);
            for (var i = 1; i <= 48; i++) c.lineTo(cx + Math.cos(i / 48 * Math.PI * 2) * rr, cy + Math.sin(i / 48 * Math.PI * 2) * rr);
            c.endFill();
        } else if (k == "beep") {
            if (typeof(FlashOS) != "undefined" && FlashOS.beep) FlashOS.beep(noteFreq(w[1]), 300);
            waitUntil = getTimer() + 320;
            return;
        } else if (k == "wait") { waitUntil = getTimer() + Number(w[1]) * 1000; return; }
        else if (k == "key") { waitKey = true; return; }
    }
}
box(_root.createEmptyMovieClip("bg", 1), 0, 0, W, H, 0x000000);
_root.onEnterFrame = function () {
    if (waitKey || getTimer() < waitUntil) return;
    step();
};
var keys = {};
keys.onKeyDown = function () {
    if (Key.getCode() == 27 && typeof(FlashOS) != "undefined" && FlashOS.exit) { FlashOS.exit(); return; }
    waitKey = false;
};
Key.addListener(keys);
