// ByroTT 4.0 "Mirage": logon.byr - the login screen (a Flash app).
// Your picture and name, and your password if you set one; then the
// desktop (launcher.byr). Copyright (c) 2026 FlashOS. All rights reserved.
// Font: GNU Unifont (SIL Open Font License 1.1).

var W = 1024, H = 768, INK = 0x000000, WHITE = 0xFFFFFF;
var cfg = {uname: "User", upic: "bird", upass: ""};
var s = FlashOS.read("byrott.cfg");
if (s != null) {
    var lines = s.split("\n");
    for (var i = 0; i < lines.length; i++) { var k = lines[i].indexOf("="); if (k > 0) cfg[lines[i].substr(0, k)] = lines[i].substr(k + 1); }
}
var SAFE = FlashOS.safeMode ? FlashOS.safeMode() : false;

function hashPass(p) {
    var h = 5381;
    p = "byrott:" + p;
    for (var i = 0; i < p.length; i++) h = ((h * 33) ^ p.charCodeAt(i)) % 2147483647;
    return "h" + h;
}
function box(mc, x, y, w, h, fill) {
    mc.beginFill(fill, 100);
    mc.moveTo(x, y); mc.lineTo(x + w, y); mc.lineTo(x + w, y + h); mc.lineTo(x, y + h); mc.lineTo(x, y);
    mc.endFill();
}
function label(mc, name, depth, x, y, w, h, text, size, color, align) {
    mc.createTextField(name, depth, x, y, w, h);
    var t = mc[name];
    t.embedFonts = true; t.selectable = false;
    var f = new TextFormat();
    f.font = "Unifont"; f.size = size < 24 ? 16 : 32; f.color = color; f.align = align ? align : "left";
    t.setNewTextFormat(f);
    t.text = text;
    return t;
}
function tbutton(parent, name, depth, x, y, w, text, onClick) {
    var b = tileClip(parent, name, depth, x, y, tileBox("slot.", w, 32));
    label(b, "t", 2, 0, 7, snap16(w), 22, text, 16, INK, "center");
    b.onRelease = onClick;
    return b;
}

// the wallpaper (black in Safe Mode)
var wall = _root.createEmptyMovieClip("wall", 1);
var wb = SAFE ? null : FlashOS.loadBitmap("pyramids-planet.jpg");
if (!wb && !SAFE) wb = FlashOS.loadBitmap("wall_sand.jpg");
if (wb) {
    wall.attachBitmap(wb, 1, "auto", true);
    var sc = Math.max(W / wb.width, H / wb.height);
    wall._xscale = wall._yscale = sc * 100;
    wall._x = (W - wb.width * sc) / 2; wall._y = (H - wb.height * sc) / 2;
} else box(wall, 0, 0, W, H, 0x000000);

// the panel
var PW = 464, PH = cfg.upass == "" ? 352 : 400;
var p = tileClip(_root, "p", 5, Math.round((W - PW) / 2 / 16) * 16, Math.round((H - PH) / 2 / 16) * 16, tileBox("win.", PW, PH));
var bar = tileClip(p, "bar", 2, 16, 16, tileStrip("title.top", "title.bot", PW - 32));
label(p, "t", 3, 26, 24, PW - 60, 22, "Welcome to ByroTT 4.0 - Mirage", 16, INK);
var av = p.createEmptyMovieClip("av", 4);
av._x = (PW - 128) / 2; av._y = 64;
var ab = FlashOS.loadBitmap("avatar_" + cfg.upic + ".png");
if (ab) av.attachBitmap(ab, 1, "auto", true);
label(p, "n", 5, 0, 200, PW, 40, cfg.uname, 32, INK, "center");
var field = null;
if (cfg.upass != "") {
    label(p, "pl", 6, 48, 254, 120, 22, "Password:", 16, INK);
    p.createTextField("pf", 7, 144, 250, 256, 28);
    field = p.pf;
    field.embedFonts = true; field.type = "input"; field.border = true; field.borderColor = INK;
    field.background = true; field.backgroundColor = WHITE; field.password = true;
    var ff = new TextFormat(); ff.font = "Unifont"; ff.size = 16; ff.color = INK;
    field.setNewTextFormat(ff);
    field.text = "";
    Selection.setFocus(field);
}
var err = label(p, "err", 8, 0, PH - 108, PW, 22, "", 16, 0xC00000, "center");
tbutton(p, "go", 9, (PW - 160) / 2, PH - 72, 160, "Log In", function () { tryLogin(); });

// restart / shut down, and the Safe Mode notes
var pw = _root.createEmptyMovieClip("pw", 6);
tbutton(pw, "rs", 1, W - 288, H - 56, 128, "Restart", function () { FlashOS.restart(); });
tbutton(pw, "sd", 2, W - 144, H - 56, 128, "Shut Down", function () { FlashOS.shutdown(); });
if (SAFE) {
    label(_root, "s1", 20, 8, 8, 200, 22, "Safe Mode", 16, WHITE);
    label(_root, "s2", 21, W - 108, 8, 100, 22, "Safe Mode", 16, WHITE);
    label(_root, "s3", 22, 8, H - 30, 200, 22, "Safe Mode", 16, WHITE);
}
var arg = FlashOS.launchArg ? FlashOS.launchArg() : "";
if (arg == "try") label(_root, "tr", 23, 0, 40, W, 22, "You are trying ByroTT: it is not installed, your files stay in memory.", 16, WHITE, "center");

function tryLogin() {
    if (cfg.upass != "" && hashPass(field.text) != cfg.upass) {
        err.text = "Wrong Password";
        field.text = "";
        Selection.setFocus(field);
        return;
    }
    FlashOS.next("launcher.byr", "login");
}
var keys = {};
keys.onKeyDown = function () { if (Key.getCode() == 13) tryLogin(); };
Key.addListener(keys);

// the pointer
Mouse.hide();
var cur = _root.createEmptyMovieClip("cur", 100);
cur.lineStyle(2, INK, 100); cur.beginFill(WHITE, 100);
cur.moveTo(0, 0); cur.lineTo(0, 22); cur.lineTo(5, 17); cur.lineTo(10, 26); cur.lineTo(14, 24); cur.lineTo(9, 15); cur.lineTo(16, 15); cur.lineTo(0, 0);
cur.endFill();
var ml = {};
ml.onMouseMove = function () { cur._x = _root._xmouse; cur._y = _root._ymouse; };
Mouse.addListener(ml);
