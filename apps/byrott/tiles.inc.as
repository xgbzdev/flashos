// ---------------------------------------------------------------- ByroTT 4.0 tiles
// Every piece of the UI comes from one picture, tileset.png, cut in 8 px
// tiles like the map of an old RPG game; tileset.txt says where each piece
// is ("name col row w h"). Text in Unifont is drawn from the letters there
// too (by the player). Edit tileset.png and the whole UI changes.
var TS = null, TMAP = null, tileCache = {};
function tilesLoad() {
    if (TMAP) return;
    TMAP = {};
    TS = FlashOS.loadBitmap("tileset.png");
    var s = FlashOS.read("tileset.txt");
    if (s == null) return;
    var l = s.split("\n");
    for (var i = 0; i < l.length; i++) {
        if (l[i].charAt(0) == "#") continue;
        var p = l[i].split(" ");
        if (p.length == 5) TMAP[p[0]] = [Number(p[1]) * 8, Number(p[2]) * 8, Number(p[3]) * 8, Number(p[4]) * 8];
    }
}
function tileHas(name) { tilesLoad(); return TS != null && TMAP[name] != undefined; }
// one piece as its own BitmapData (kept: the same piece is shared)
function tileBmp(name) {
    tilesLoad();
    if (tileCache[name] != undefined) return tileCache[name];
    var r = TMAP[name], b = null;
    if (r && TS) {
        b = new flash.display.BitmapData(r[2], r[3], true, 0);
        b.copyPixels(TS, {x: r[0], y: r[1], width: r[2], height: r[3]}, {x: 0, y: 0});
    }
    tileCache[name] = b;
    return b;
}
function tileTo(dst, name, x, y) {
    var r = TMAP[name];
    if (r && TS) dst.copyPixels(TS, {x: r[0], y: r[1], width: r[2], height: r[3]}, {x: x, y: y});
}
// the colour in the middle of a piece (solid pieces fill big areas faster)
function tileColor(name) {
    var b = tileBmp(name);
    return b ? b.getPixel(b.width >> 1, b.height >> 1) : 0xFFFFFF;
}
function snap16(v) { return Math.max(32, Math.ceil(v / 16) * 16); }
// a box from a set of 9 pieces ("win." or "slot."): corners, edges, middle
function tileBox(pre, w, h) {
    tilesLoad();
    w = snap16(w); h = snap16(h);
    var b = new flash.display.BitmapData(w, h, true, 0);
    b.fillRect({x: 16, y: 16, width: w - 32, height: h - 32}, 0xFF000000 | tileColor(pre + "f"));
    for (var x = 16; x < w - 16; x += 16) { tileTo(b, pre + "t", x, 0); tileTo(b, pre + "b", x, h - 16); }
    for (var y = 16; y < h - 16; y += 16) { tileTo(b, pre + "l", 0, y); tileTo(b, pre + "r", w - 16, y); }
    tileTo(b, pre + "tl", 0, 0); tileTo(b, pre + "tr", w - 16, 0);
    tileTo(b, pre + "bl", 0, h - 16); tileTo(b, pre + "br", w - 16, h - 16);
    return b;
}
// a strip w wide of two piece rows (title bars, the menu bar): 32 px tall
// (or h, cut at the bottom)
function tileStrip(top, bot, w, h) {
    tilesLoad();
    if (h == undefined || h > 32) h = 32;
    var b = new flash.display.BitmapData(Math.max(1, w), h, true, 0);
    for (var x = 0; x < w; x += 16) { tileTo(b, top, x, 0); tileTo(b, bot, x, 16); }
    return b;
}
// a piece repeated over an area (w, h multiples of its size)
function tileFill(name, w, h) {
    tilesLoad();
    var r = TMAP[name], b = new flash.display.BitmapData(Math.max(1, w), Math.max(1, h), true, 0);
    if (!r) return b;
    for (var y = 0; y < h; y += r[3]) for (var x = 0; x < w; x += r[2]) tileTo(b, name, x, y);
    return b;
}
function tileClip(parent, name, depth, x, y, bmp) {
    var mc = parent.createEmptyMovieClip(name, depth);
    mc._x = x; mc._y = y;
    if (bmp) mc.attachBitmap(bmp, 1, "never", false);
    return mc;
}
