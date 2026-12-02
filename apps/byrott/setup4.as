// ByroTT 4.0 "Mirage" Setup (setup.byr)
// Copyright (c) 2026 FlashOS. All rights reserved.
// Font: GNU Unifont (SIL Open Font License 1.1), like the Scratch mock-up.
// A cyan panel on black, pixel text, keys: Space = next, Esc = back.

var W = 1024, H = 768;
var PIX = "Unifont";
var INK = 0x000000, WHITE = 0xFFFFFF, C1 = 0x1EC8DC;
var PX = 150, PY = 110, PW = 724, PH = 548;      // the panel
var MIN_MB = 2048;                               // 2 GB

function fmt(size, color, align) {
    var f = new TextFormat();
    f.font = PIX; f.size = size < 24 ? 16 : 32; f.color = color; f.align = align ? align : "left";
    return f;
}
function label(mc, name, depth, x, y, w, h, text, size, color, align) {
    mc.createTextField(name, depth, x, y, w, h);
    var t = mc[name];
    t.embedFonts = true; t.selectable = false; t.multiline = true; t.wordWrap = true;
    t.setNewTextFormat(fmt(size, color, align));
    t.text = text;
    return t;
}
function box(mc, x, y, w, h, fill) {
    mc.beginFill(fill, 100);
    mc.moveTo(x, y); mc.lineTo(x + w, y); mc.lineTo(x + w, y + h); mc.lineTo(x, y + h); mc.lineTo(x, y);
    mc.endFill();
}

// ---------------------------------------------------------------- the screen
var bg = _root.createEmptyMovieClip("bg", 1);
box(bg, 0, 0, W, H, 0x000000);
var panel = _root.createEmptyMovieClip("panel", 2);
// cyan, getting paler towards the bottom (drawn in bands: a 2000s look)
for (var i = 0; i < 32; i++) {
    var t = i / 31;
    var r = Math.round(0x6C + (0xD0 - 0x6C) * t), g = Math.round(0xDE + (0xF2 - 0xDE) * t), b = Math.round(0xE2 + (0xF4 - 0xE2) * t);
    box(panel, PX, PY + Math.floor(i * PH / 32), PW, Math.ceil(PH / 32) + 1, (r << 16) | (g << 8) | b);
}
var page = null, next = null, back = null, footL, footR;

function newPage() {
    if (page) page.removeMovieClip();
    page = _root.createEmptyMovieClip("page", 10);
    next = null; back = null; tiles = []; kbdRows = []; netRows = [];
    footR = label(page, "fr", 90, PX + 40, PY + PH - 50, PW - 60, 40, "", 32, INK, "right");
    footL = label(page, "fl", 91, PX + 20, PY + 14, 400, 24, "", 16, 0x30474A, "left");
    return page;
}
function heading(p, text) { return label(p, "h", 1, PX + 50, PY + 50, PW - 80, 150, text, 32, INK); }
function body(p, y, text) { return label(p, "b", 2, PX + 50, y, PW - 100, 300, text, 16, INK); }
function logo(p, x, y, size, col) {
    var bm = FlashOS.loadBitmap(size > 140 ? "logo_big.png" : (size > 44 ? "logo_mid.png" : "logo_small.png"));
    var mc = p.createEmptyMovieClip("lg", 3);
    mc._x = x; mc._y = y;
    if (bm) { mc.attachBitmap(bm, 1, "auto", true); mc._xscale = mc._yscale = size / bm.width * 100; }
    if (col != undefined) new Color(mc).setRGB(col);
    return mc;
}

// 1. welcome
function welcome() {
    var p = newPage();
    logo(p, PX + 50, PY + 46, 128);
    label(p, "h", 1, PX + 200, PY + 70, PW - 240, 100, "Welcome to\nByroTT 4.0 - Mirage", 32, INK);
    body(p, PY + 210, "This Setup will install ByroTT on your hard disk.\n\n" +
         "ByroTT 4.0 runs on Linux, with the FlashOS player for its Flash apps (.swf and .byr).\n\n" +
         "Press T to try ByroTT without installing it (your files stay in memory).");
    footR.text = "Press Space to Go Next";
    footL.text = "T = Try ByroTT";
    next = keyboardPage;
    back = null;
}

// 2. the keyboard layout (saved in byrott.cfg; Settings can change it)
var KBD = [["us", "English (US)"], ["uk", "English (UK)"], ["it", "Italiano"], ["de", "Deutsch"], ["fr", "Francais"], ["es", "Espanol"]];
var kbdSel = 0, kbdRows = [];
function saveKeyboard(code) {
    if (FlashOS.setKeyboard) FlashOS.setKeyboard(code);
    var s = FlashOS.read("byrott.cfg"), out = "";
    if (s != null) {
        var l = s.split("\n");
        for (var i = 0; i < l.length; i++) if (l[i] != "" && l[i].indexOf("keyboard=") != 0) out += l[i] + "\n";
    }
    FlashOS.write("byrott.cfg", out + "keyboard=" + code + "\n");
}
function keyboardPage() {
    var p = newPage();
    heading(p, "Choose Your Keyboard");
    var cur = FlashOS.keyboard ? FlashOS.keyboard() : "us";
    kbdRows = [];
    for (var i = 0; i < KBD.length; i++) {
        if (KBD[i][0] == cur) kbdSel = i;
        var r = p.createEmptyMovieClip("k" + i, 20 + i);
        r._x = PX + 50; r._y = PY + 120 + i * 48;
        r.fr = r.createEmptyMovieClip("fr", 1);
        label(r, "t", 2, 16, 8, 500, 36, KBD[i][1], 32, INK);
        r.idx = i;
        r.onRelease = function () { kbdSel = this.idx; paintKbd(); };
        kbdRows.push(r);
    }
    paintKbd();
    body(p, PY + 420, "Try it here:");
    p.createTextField("try", 40, PX + 160, PY + 416, 400, 28);
    p.tryF = p["try"];
    p.tryF.embedFonts = true; p.tryF.type = "input"; p.tryF.border = true; p.tryF.background = true;
    p.tryF.backgroundColor = WHITE; p.tryF.borderColor = INK;
    p.tryF.setNewTextFormat(fmt(16, INK));
    footR.text = "Press Space to Go Next";
    footL.text = "Up/Down = Layout   Esc = Back";
    next = function () { saveKeyboard(KBD[kbdSel][0]); wifiPage(); };
    back = welcome;
}
function paintKbd() {
    for (var i = 0; i < kbdRows.length; i++) {
        var r = kbdRows[i];
        r.fr.clear();
        box(r.fr, 0, 0, 560, 44, i == kbdSel ? 0x000000 : 0xFFFFFF);
        r.t.textColor = i == kbdSel ? WHITE : INK;
    }
    if (FlashOS.setKeyboard) FlashOS.setKeyboard(KBD[kbdSel][0]);
}

// 3. Wi-Fi (skip it with a cable, or no Wi-Fi card)
var nets = [], netSel = 0, netRows = [], passF = null, typing = false;
function wifiPage() {
    var p = newPage();
    heading(p, "Connect to Wi-Fi");
    typing = false; passF = null;
    footR.text = "Press Space to Go Next";
    footL.text = "Esc = Back";
    next = drives;
    back = keyboardPage;
    var st = FlashOS.wifiStatus ? FlashOS.wifiStatus() : {card: false};
    if (!st.card) { body(p, PY + 150, "No Wi-Fi card was found.\n\nWith a network cable ByroTT connects by itself."); return; }
    body(p, PY + 120, "Looking for networks...");
    setTimeout(function () { nets = FlashOS.wifiScan(); wifiList(); }, 100);
}
function wifiList() {
    var p = newPage();
    heading(p, "Connect to Wi-Fi");
    var st = FlashOS.wifiStatus();
    body(p, PY + 100, st.state == "COMPLETED" ? "Connected to " + st.ssid + "." : "Pick a network and press Enter (or Space to skip).");
    netRows = [];
    for (var i = 0; i < nets.length && i < 7; i++) {
        var r = p.createEmptyMovieClip("n" + i, 20 + i);
        r._x = PX + 50; r._y = PY + 140 + i * 40;
        r.fr = r.createEmptyMovieClip("fr", 1);
        label(r, "t", 2, 12, 9, 520, 22, nets[i].ssid + (nets[i].secure ? "   (password)" : "   (open)") + "   " + nets[i].signal + "%", 16, INK);
        r.idx = i;
        r.onRelease = function () { netSel = this.idx; paintNets(); joinNet(); };
        netRows.push(r);
    }
    if (nets.length == 0) body(p, PY + 150, "No Wi-Fi networks found.");
    netSel = 0;
    paintNets();
    footR.text = "Press Space to Go Next";
    footL.text = "Up/Down = Network   Enter = Connect   Esc = Back";
    next = drives;
    back = keyboardPage;
}
function paintNets() {
    for (var i = 0; i < netRows.length; i++) {
        netRows[i].fr.clear();
        box(netRows[i].fr, 0, 0, 600, 36, i == netSel ? 0x000000 : 0xFFFFFF);
        netRows[i].t.textColor = i == netSel ? WHITE : INK;
    }
}
function joinNet() {
    if (!nets.length) return;
    var n = nets[netSel];
    if (!n.secure) { connectNet(""); return; }
    label(page, "pl", 60, PX + 50, PY + 440, 200, 22, "Password:", 16, INK);
    page.createTextField("pw", 61, PX + 160, PY + 436, 400, 28);
    passF = page.pw;
    passF.embedFonts = true; passF.type = "input"; passF.border = true; passF.background = true;
    passF.backgroundColor = WHITE; passF.borderColor = INK; passF.password = true;
    passF.setNewTextFormat(fmt(16, INK));
    passF.text = "";
    Selection.setFocus(passF);
    typing = true;
    footL.text = "Type the password, then Enter";
}
function connectNet(pass) {
    typing = false;
    body(page, PY + 480, "Connecting...");
    setTimeout(function () {
        var r = FlashOS.wifiConnect(nets[netSel].ssid, pass);
        wifiList();
        body(page, PY + 440, r == "ok" ? "Connected. Press Space to go on." : "Not connected: " + r + ".");
    }, 150);
}

// 4. which drive
var disks = [], sel = -1, tiles = [];
function gbText(mb) {
    var gb = Math.floor(mb / 1024 * 100) / 100, s = "" + gb, k = s.indexOf(".");
    if (k < 0) s += ",00"; else { s = s.substr(0, k) + "," + s.substr(k + 1); if (s.length - k < 3) s += "0"; }
    return s;
}
function drives() {
    var p = newPage();
    heading(p, "In What Drive do you want\nInstall Byrott\n(Minimun Space Required is 2GB)");
    disks = FlashOS.disks ? FlashOS.disks() : [];
    tiles = [];
    sel = -1;
    var letters = "ABCD";
    for (var i = 0; i < disks.length && i < 4; i++) {
        var tl = p.createEmptyMovieClip("d" + i, 20 + i);
        tl._x = PX + 50 + i * 160; tl._y = PY + 210;
        tl.idx = i;
        tl.ok = disks[i].mb >= MIN_MB;
        tl.fr = tl.createEmptyMovieClip("fr", 1);
        label(tl, "t", 2, 10, 56, 134, 120, letters.charAt(i) + "\n(" + gbText(disks[i].mb) + "\nGB FREE)", 32, tl.ok ? WHITE : 0x8A8A8A);
        tl.paint = function () {
            this.fr.clear();
            if (sel == this.idx) box(this.fr, -5, -5, 154, 226, WHITE);
            box(this.fr, 0, 0, 144, 216, this.ok ? 0x000000 : 0x2A2A2A);
        };
        tl.onRelease = function () { if (this.ok) { sel = this.idx; paintTiles(); } };
        tiles.push(tl);
        if (sel < 0 && tl.ok) sel = i;
    }
    paintTiles();
    if (disks.length == 0)
        body(p, PY + 230, "No hard disk was found.\n\nVirtualBox: Settings, Storage: add a hard disk on an IDE controller.");
    else if (sel < 0)
        body(p, PY + 440, "No drive has 2 GB. Please use a bigger hard disk.");
    footR.text = "Press Space to Go Next";
    footL.text = "Esc = Back   Arrows = Drive";
    next = function () { if (sel >= 0) ready(); };
    back = wifiPage;
}
function paintTiles() { for (var i = 0; i < tiles.length; i++) tiles[i].paint(); }
function moveSel(d) {
    var n = sel;
    for (var k = 0; k < tiles.length; k++) {
        n += d;
        if (n < 0 || n >= tiles.length) return;
        if (tiles[n].ok) { sel = n; paintTiles(); return; }
    }
}

// 3. ready
function ready() {
    var p = newPage();
    var letters = "ABCD";
    heading(p, "Ready to Install ByroTT\non Drive " + letters.charAt(sel));
    body(p, PY + 170,
         "- EVERYTHING ON THIS DRIVE WILL BE ERASED.\n\n" +
         "- The computer will start ByroTT from now on, even with the CD inside.\n\n" +
         "- Press F8 while it starts for Safe Mode and CLI Mode.\n\n" +
         "- Files you saved while trying ByroTT come along.");
    footR.text = "Press Space to Install";
    footL.text = "Esc = Back";
    next = install;
    back = drives;
}
var installing = false;
function install() {
    installing = true;
    var p = newPage();
    heading(p, "INSTALLING PLEASE DO NOT\nSHUT DOWN IT CAN POTENTIALLY\nBRICK YOUR COMPUTER!");
    next = null; back = null;
    // let this page show first: the install itself stops everything else
    setTimeout(function () {
        var r = FlashOS.install ? FlashOS.install(sel) : "this FlashOS cannot install other systems";
        installing = false;
        if (r == "ok") done();
        else if (r == "cancelled") ready();
        else failed(r);
    }, 200);
}

// 4. done
function done() {
    var p = newPage();
    logo(p, PX + 50, PY + 46, 128);
    label(p, "h", 1, PX + 200, PY + 70, PW - 240, 100, "Done Restart", 32, INK);
    body(p, PY + 230, "ByroTT is installed. The computer will restart and start ByroTT.\n\nYou can leave the CD in the drive.");
    footR.text = "Press Space to Restart";
    footL.text = "";
    next = function () { FlashOS.restart(); };
    back = null;
}
function failed(msg) {
    var p = newPage();
    heading(p, "ByroTT was not\nInstalled");
    body(p, PY + 170, "Reason: " + msg + ".\n\nStart the computer from the ByroTT CD and try again.");
    footR.text = "Press Space to Exit";
    footL.text = "Esc = Back";
    next = welcome;
    back = ready;
}

var keys = {};
keys.onKeyDown = function () {
    var c = Key.getCode();
    if (typing) {                       /* the Wi-Fi password field */
        if (c == 13) connectNet(passF.text);
        else if (c == 27) { typing = false; wifiList(); }
        return;
    }
    if (page && page.tryF && Selection.getFocus() != null && c != 27 && c != 38 && c != 40) return;   /* "try it here" */
    if (kbdRows.length && page.k0) { if (c == 38 && kbdSel > 0) { kbdSel--; paintKbd(); return; } if (c == 40 && kbdSel < KBD.length - 1) { kbdSel++; paintKbd(); return; } }
    if (netRows.length && page.n0) {
        if (c == 38 && netSel > 0) { netSel--; paintNets(); return; }
        if (c == 40 && netSel < netRows.length - 1) { netSel++; paintNets(); return; }
        if (c == 13) { joinNet(); return; }
    }
    if (c == 32 && next) next();
    else if (c == 27 && back) back();
    else if (c == 84 && !installing) FlashOS.next("logon.byr", "try");
    else if (c == 37 && tiles.length) moveSel(-1);
    else if (c == 39 && tiles.length) moveSel(1);
};
Key.addListener(keys);
welcome();
