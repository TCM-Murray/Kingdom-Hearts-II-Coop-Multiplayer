// The pictures with our own words or portraits in them, made from the player's own HD textures:
//   Title(): the title screen's LOAD (CO-OP) label (TODO 5.7, src/dll/title_menu.cpp). The row labels are pictures in title
//     texture 8 (and its copies 9, 10, 11, which differ only in the GAME SETTINGS key icon); our DLL turns the THEATER row
//     into LOAD (CO-OP), so that row's picture is redrawn in each file with the words of its language. The game picks the
//     file of its own language, so the label follows it by itself.
//   Chip(): Chip's portrait in a free corner of the Gummi help bar's texture, for our co-op bar (src/dll/gummi_menu.cpp).
//   Counter(): ROXAS under SORA in the Grim Reaper's counter (TODO 1.291, 3.31; src/dll/mission_sync.cpp's kPlayerCounters).
// The source of each file is what the game would show without our mod: the highest mod in Mods Manager's list that has it,
// else the game's own; so it works with or without texture mods. Prepare.cs makes them again after those change.
using System.Text.RegularExpressions;
using SixLabors.ImageSharp;
using SixLabors.ImageSharp.Formats.Png;
using SixLabors.ImageSharp.PixelFormats;
using SixLabors.ImageSharp.Processing;
using Pic = SixLabors.ImageSharp.Image<SixLabors.ImageSharp.PixelFormats.Rgba32>;

class Labels(string data, List<string> mods, string outDir)
{
    const int Ink = 24;  // alpha over this counts as ink

    // Each picture asked for and the file it came from: Prepare.cs makes them again when that changes.
    public readonly Dictionary<string, string> Used = [];
    public string? Source(string rel)
    {
        var path = mods.Append(data).Select(m => Path.Combine(m, rel)).FirstOrDefault(File.Exists);
        Used[rel] = path ?? "";
        return path;
    }

    static int Round(double v) => (int)Math.Round(v);
    static double Median(IEnumerable<double> values)
    {
        var v = values.Order().ToList();
        return (v[(v.Count - 1) / 2] + v[v.Count / 2]) / 2;
    }

    static Pic Lanczos(Pic p, int w, int h) => p.Clone(c => c.Resize(w, h, KnownResamplers.Lanczos3));
    static Pic Cut(Pic p, int x0, int y0, int x1, int y1) => p.Clone(c => c.Crop(Rectangle.FromLTRB(x0, y0, x1, y1)));

    void Save(Pic p, string rel)
    {
        var path = Path.Combine(outDir, rel);
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        p.Save(path, new PngEncoder { ColorType = PngColorType.RgbWithAlpha, BitDepth = PngBitDepth.Bit8, IgnoreMetadata = true });
    }

    public void Others()  // all but the title's, which the game's start waits for (Prepare.cs)
    {
        Chip();
        Counter();
    }

    // ---- the title's label ----
    // Row rectangles on the 256x256 texture (SEQD #7 frames 0, 2, 4, 26; VERIFIED_OFFSETS 'Title label textures')
    static readonly Dictionary<string, (int Y0, int Y1)> Rows = new() { ["new"] = (33, 53), ["load"] = (57, 77), ["theater"] = (80, 100), ["back"] = (133, 153) };
    const string TargetRow = "theater";
    static readonly Dictionary<string, (string New, string Load, string Theater, string Back, string Label)> Texts = new()
    {   // the game's own labels per language (read off the textures, 2026-10-10), then ours
        ["EN"] = ("NEW GAME", "LOAD", "THEATER", "BACK", "LOAD (CO-OP)"),
        ["FR"] = ("NOUVELLE PARTIE", "CHARGER UNE PARTIE", "THÉÂTRE", "RETOUR", "CHARGER (CO-OP)"),
        ["DE"] = ("NEUES SPIEL", "LADEN", "KINO", "ZURÜCK", "LADEN (KOOP)"),
        ["IT"] = ("NUOVO GIOCO", "CARICA", "TEATRO", "INDIETRO", "CARICA (CO-OP)"),
        ["ES"] = ("NUEVA PARTIDA", "CARGAR", "ESCENAS", "ATRÁS", "CARGAR (CO-OP)"),
    };
    static readonly Dictionary<string, string> PrefixLang = new() { ["-"] = "EN", ["US_"] = "EN", ["UK_"] = "EN", ["FR_"] = "FR", ["GR_"] = "DE", ["IT_"] = "IT", ["SP_"] = "ES" };
    static readonly Regex TitleName = new(@"^(-|[A-Z]{2}_title_2ld)(8|9|10|11)\.png$");

    static string? Lang(string name) => PrefixLang.GetValueOrDefault(name.StartsWith('-') ? "-" : name[..3]);

    // Column runs of ink, joining runs closer than minGap (accents, thin joins).
    static List<(int A, int B)> Runs(Pic p, int y0, int y1, int minGap)
    {
        var runs = new List<(int A, int B)>();
        for (var x = 0; x < p.Width; ++x)
        {
            if (!Enumerable.Range(y0, y1 - y0).Any(y => p[x, y].A > Ink)) continue;
            if (runs.Count > 0 && x - (runs[^1].B - 1) <= minGap) runs[^1] = (runs[^1].A, x + 1);
            else runs.Add((x, x + 1));
        }
        return runs;
    }

    class Glyphs
    {
        public readonly Dictionary<char, Pic> Of = [];  // trimmed to the ink (letters are capitals: same height in a set)
        public readonly List<double> Gaps = [], Words = [], Left = [];
        public (int Top, int Bottom)? Cap;              // of the letters in the target row of the file being changed

        public void Add(string path, string lang, bool primary)
        {
            using var img = Image.Load<Rgba32>(path);
            var s = img.Width / 256.0;
            var t = Texts[lang];
            var caps = new Dictionary<string, (int, int)>();
            foreach (var (row, text) in new[] { ("new", t.New), ("load", t.Load), ("theater", t.Theater), ("back", t.Back) })
            {
                int y0 = Round(Rows[row].Y0 * s), y1 = Round(Rows[row].Y1 * s);
                var runs = Runs(img, y0, y1, Math.Max(1, (int)(s * 0.75)));
                var chars = text.Replace(" ", "");
                // Some textures (UK) have stray Japanese labels on the right of a row: drop runs after a wide gap.
                if (runs.Count > chars.Length && runs[chars.Length].A - runs[chars.Length - 1].B > 8 * s) runs = runs[..chars.Length];
                if (runs.Count != chars.Length) continue;
                List<double> tops = [], bottoms = [];
                for (var i = 0; i < chars.Length; ++i)
                {
                    int a = Math.Max(0, runs[i].A - 1), b = Math.Min(img.Width, runs[i].B + 1);  // keep the soft edge
                    var ink = Enumerable.Range(y0, y1 - y0).Where(y => Enumerable.Range(a, b - a).Any(x => img[x, y].A > 4)).ToList();
                    if (!char.IsAscii(chars[i])) continue;
                    tops.Add(ink[0] - y0);
                    bottoms.Add(ink[^1] + 1 - y0);
                    if (!Of.ContainsKey(chars[i])) Of[chars[i]] = Cut(img, a, ink[0], b, ink[^1] + 1);
                }
                caps[row] = ((int)Median(tops), (int)Median(bottoms));
                if (!primary) continue;
                var at = 0;
                foreach (var word in text.Split(' '))
                {
                    if (at > 0) Words.Add((runs[at].A - runs[at - 1].B) / s);
                    for (var k = 1; k < word.Length; ++k) Gaps.Add((runs[at + k].A - runs[at + k - 1].B) / s);
                    at += word.Length;
                }
                Left.Add(runs[0].A / s);
            }
            if (primary)
                Cap = caps.TryGetValue(TargetRow, out var c) || caps.TryGetValue("load", out c) ? c : caps.Count > 0 ? caps.Values.First() : null;
        }

        public bool Has(string label) => label.All(c => c == ' ' || Of.ContainsKey(c is '(' or ')' ? 'C' : c == '-' ? 'L' : c));

        // "(", ")" and "-" are built from parts of C and L. null = no such letter in this texture set.
        public Pic? Get(char c, int h)
        {
            if (Of.TryGetValue(c, out var g)) return g.Height == h ? g : Lanczos(g, Math.Max(1, Round((double)g.Width * h / g.Height)), h);
            if (c is '(' or ')')
            {
                if (Get('C', h) is not { } whole) return null;
                var half = Cut(whole, 0, 0, Math.Max(2, (int)(whole.Width * 0.42)), h);
                if (c == ')') half.Mutate(m => m.Flip(FlipMode.Horizontal));
                return half;
            }
            if (c != '-' || Get('L', h) is not { } l) return null;
            var full = Enumerable.Range(0, h).Where(y => Enumerable.Range(0, l.Width).Count(x => l[x, y].A > Ink) > 0.6 * l.Width).ToList();  // L's bottom bar
            var bar = Cut(l, 0, full.Count > 0 ? full[0] : h - 2, Math.Max(2, (int)(l.Width * 0.7)), full.Count > 0 ? full[^1] + 1 : h);
            var dash = new Pic(bar.Width, h);
            Paste(dash, bar, 0, h / 2 - bar.Height / 2, bar.Width);
            return dash;
        }
    }

    // The first `width` columns of p over to at (x0, y0): each channel's larger value, so soft edges join.
    static void Paste(Pic to, Pic p, int x0, int y0, int width)
    {
        for (var y = 0; y < p.Height; ++y)
            for (var x = 0; x < width; ++x)
            {
                Rgba32 a = to[x0 + x, y0 + y], b = p[x, y];
                to[x0 + x, y0 + y] = new Rgba32(Math.Max(a.R, b.R), Math.Max(a.G, b.G), Math.Max(a.B, b.B), Math.Max(a.A, b.A));
            }
    }

    static bool Compose(Pic img, Glyphs g, string label)
    {
        var s = img.Width / 256.0;
        int y0 = Round(Rows[TargetRow].Y0 * s), height = Round(Rows[TargetRow].Y1 * s) - y0;
        var (top, bottom) = g.Cap ?? ((int)(3 * s / 4), (int)(height - 3 * s / 4));
        double gap = (g.Gaps.Count > 0 ? Median(g.Gaps) : 3) * s, word = g.Words.Count > 0 ? Median(g.Words) * s : gap * 3;
        double left = g.Left.Count > 0 ? g.Left.Min() * s : 0;
        var parts = label.Select(c => c == ' ' ? null : g.Get(c, bottom - top)).ToList();
        if (label.Zip(parts).Any(p => p.First != ' ' && p.Second == null)) return false;
        double Width(double k) => parts.Select((p, i) => p == null ? (word - gap) * k : p.Width + (i > 0 ? gap * k : 0)).Sum();
        double room = 256 * s - left - s, tight = 1;
        while (Width(tight) > room && tight > 0.2) tight -= 0.05;
        var total = Width(tight);
        var row = new Pic((int)Math.Ceiling(256 * s), height);
        var x = left;
        for (var i = 0; i < parts.Count; ++i)
        {
            if (parts[i] is not { } p) { x += (word - gap) * tight; continue; }
            if (i > 0) x += gap * tight;
            Paste(row, p, Round(x), top, Math.Min(p.Width, row.Width - Round(x)));
            x += p.Width;
        }
        if (total > room) row = Lanczos(row, (int)(row.Width * room / total), height);  // still too long: squeeze the whole label
        for (var y = 0; y < height; ++y)
            for (var c = 0; c < img.Width; ++c) img[c, y0 + y] = c < row.Width ? row[c, y] : default;
        return true;
    }

    static IEnumerable<string> Pngs(string dir, string pattern) =>
        Directory.Exists(dir) ? Directory.GetFiles(dir, pattern).Order(StringComparer.OrdinalIgnoreCase) : [];

    public void Title()
    {
        var menu = Path.Combine(data, "remastered", "menu");
        var folders = Directory.GetDirectories(menu).Select(d => Path.Combine(d, "title.2ld")).Order(StringComparer.OrdinalIgnoreCase).ToList();
        var labels = folders.SelectMany(d => Pngs(d, "*.png")).Select(own => Path.GetRelativePath(data, own))
            .Select(rel => (Rel: rel, Name: TitleName.Match(Path.GetFileName(rel)))).Where(f => f.Name.Success && Lang(f.Name.Value) != null)
            .Select(f => (f.Rel, Number: f.Name.Groups[2].Value, Lang: Lang(f.Name.Value)!, From: Source(f.Rel)!)).ToList();
        Parallel.ForEach(labels, f =>
        {
            var g = new Glyphs();
            g.Add(f.From, f.Lang, primary: true);
            var label = Texts[f.Lang].Label;
            // The letters: the same texture set first (the source's folder, same copy number), then the game's own files.
            foreach (var p in Pngs(Path.GetDirectoryName(f.From)!, $"*{f.Number}.png").Concat(folders.SelectMany(d => Pngs(d, $"*{f.Number}.png"))).TakeWhile(_ => !g.Has(label)))
                if (p != f.From && TitleName.IsMatch(Path.GetFileName(p)) && Lang(Path.GetFileName(p)) is { } other) g.Add(p, other, primary: false);
            using var img = Image.Load<Rgba32>(f.From);
            // Every file has to be made: in a language without it the row would still say THEATER.
            if (!Compose(img, g, label)) throw new InvalidDataException($"{f.From}: letters for {label} are missing in this texture set");
            Save(img, f.Rel);
        });
        if (labels.Count == 0) throw new InvalidDataException("no title label textures found");
        Console.WriteLine($"{labels.Count} title label textures");
    }

    // ---- Chip's portrait ----
    static readonly Rectangle ChipBox = Rectangle.FromLTRB(229, 4, 452, 300);  // on the Gummi Editor's 512x512 sheet (Dale left, Chip right)
    static readonly Rectangle Spot = Rectangle.FromLTRB(340, 57, 384, 118);    // on the 512x256 texture; must match kChipUv in gummi_menu.cpp

    void Chip()
    {
        var sheet = Source(Path.Combine("remastered", "gumimenu", "us", "gumiedit.bar", "US_gumiedit_bar5.png")) ?? throw new InvalidDataException("no Gummi Editor sheet");
        using var editor = Image.Load<Rgba32>(sheet);
        using var chip = editor.Clone(c => c.Crop(ChipBox));
        var bars = Directory.GetDirectories(Path.Combine(data, "remastered", "gumimenu"))
            .SelectMany(d => Pngs(Path.Combine(d, "gumimenu.bar"), "*_gumimenu_bar4.png")).ToList();
        if (bars.Count == 0) throw new InvalidDataException("no gumimenu textures found");
        foreach (var rel in bars.Select(b => Path.GetRelativePath(data, b)))
        {
            var src = Source(rel)!;
            using var img = Image.Load<Rgba32>(src);
            var s = img.Width / 512;
            var box = new Rectangle(Spot.X * s, Spot.Y * s, Spot.Width * s, Spot.Height * s);
            var k = Math.Min((double)box.Width / chip.Width, (double)box.Height / chip.Height);
            using var fitted = Lanczos(chip, Round(chip.Width * k), Round(chip.Height * k));  // bottom centred like Dale: his round cut sits on the bar's disc
            int left = box.X + (box.Width - fitted.Width) / 2, top = box.Bottom - fitted.Height;
            for (var y = box.Top; y < box.Bottom; ++y)
                for (var x = box.Left; x < box.Right; ++x)
                {
                    if (img[x, y].A != 0) throw new InvalidDataException($"{src}: the spot for Chip isn't empty");
                    img[x, y] = x >= left && x < left + fitted.Width && y >= top ? fitted[x - left, y - top] : default;
                }
            Save(img, rel);
        }
        Console.WriteLine($"{bars.Count} Gummi help bar textures");
    }

    // ---- the Grim Reaper's counter ----
    // The fight's counter 0 (the host's medals) draws its label, sprite 0 of its sequence, from texels 1,46 - 96,63. It reads
    // SORA and stays. ROXAS goes LabelShift texel rows lower, where nothing draws; our DLL gives the friend's counter a copy
    // of the sequence with sprite 0 moved down as many rows. ROXAS is SORA's own letters laid out again; the font has no X in
    // any mission picture (L2433), so the X is two strokes drawn as thick and as steep as K's arms in BERSERK. Every letter
    // is drawn from its yellow alone, with the labels' black shadow put back under it; SORA drawn that way must match the
    // game's picture, or it stops.
    const string Mission = "CA01_MS204.bar";
    static readonly (int X0, int Y0, int X1, int Y1) Label = (1, 46, 96, 63);  // texels (sprite 0 of ct_c_0.sqd, L2112)
    const int LabelShift = 19;                                                 // kPlayerCounters' row in mission_sync.cpp moves the friend's label as much
    static readonly (int X0, int Y0, int X1, int Y1) Free = (0, 64, 104, 85);  // texels no sprite of the sequence uses (L2112)
    const int Shadow = 2, ShadowAlpha = 127;                                   // the black shadow: texels right and down, its alpha (L2433)
    static readonly double[] Yellow = [255, 253, 0];                           // the letters' face
    const double XSlope = 11 / 13.0, XThick = 2.5;                             // K's arms: columns a row, and texels across a row
    const double SelfCheck = 6;                                                // SORA redrawn: mean alpha error allowed, of 255 (each language's: about 1.8)

    // The yellow face's coverage, 0 to 1: yellow over nothing (its alpha) or over the black shadow (its green).
    static double Cover(Rgba32 c) => c.B < 90 && c.R > 0.8 * c.G && c.G > 40 ? c.A / 255.0 * Math.Min(1, c.G / Yellow[1]) : 0;

    static double[,] Map(int h, int w, Func<int, int, double> f)
    {
        var a = new double[h, w];
        for (var y = 0; y < h; ++y) for (var x = 0; x < w; ++x) a[y, x] = f(y, x);
        return a;
    }

    static double[,] XGlyph(int h, double s)
    {
        const int fine = 4;  // samples a pixel, each way
        double thick = XThick * s;
        bool In(double x, double y) => (x >= (h - 1 - y) * XSlope && x < (h - 1 - y) * XSlope + thick) || (x >= y * XSlope && x < y * XSlope + thick);
        return Map(h, (int)Math.Ceiling((h - 1) * XSlope + thick), (y, x) =>
            Enumerable.Range(0, fine * fine).Count(i => In(x + i % fine / (double)fine, y + i / fine / (double)fine)) / (double)(fine * fine));
    }

    // Each (coverage, x, y) in yellow over the black shadow.
    static Pic Render(int h, int w, IEnumerable<(double[,] G, int X, int Y)> placed, double s)
    {
        var f = new double[h, w];
        foreach (var (g, x0, y0) in placed)
            for (var y = 0; y < g.GetLength(0); ++y)
                for (var x = 0; x < g.GetLength(1); ++x) f[y0 + y, x0 + x] = Math.Max(f[y0 + y, x0 + x], g[y, x]);
        var d = Round(Shadow * s);
        var pic = new Pic(w, h);
        for (var y = 0; y < h; ++y)
            for (var x = 0; x < w; ++x)
            {
                var a = f[y, x] + (y >= d && x >= d ? f[y - d, x - d] * ShadowAlpha / 255 : 0) * (1 - f[y, x]);
                byte Byte(double v) => (byte)Math.Clamp(Math.Round(v), 0, 255);
                byte Face(int c) => Byte(Yellow[c] * f[y, x] / Math.Max(a, 1e-6));
                pic[x, y] = new Rgba32(Face(0), Face(1), Face(2), Byte(a * 255));
            }
        return pic;
    }

    static void Relabel(Pic pic, string name)
    {
        var s = pic.Width / 128.0;
        int bx = Round(Label.X0 * s), by = Round(Label.Y0 * s), w = Round(Label.X1 * s) - bx, h = Round(Label.Y1 * s) - by;
        for (var y = Round(Free.Y0 * s); y < Round(Free.Y1 * s); ++y)
            for (var x = Round(Free.X0 * s); x < Round(Free.X1 * s); ++x)
                if (pic[x, y].A > Ink) throw new InvalidDataException($"{name}: the rows under the label aren't empty");
        var f = Map(h, w, (y, x) => Cover(pic[bx + x, by + y]));
        var spans = new List<(int A, int B)>();
        for (var x = 0; x < w; ++x)
            if (Enumerable.Range(0, h).Any(y => f[y, x] > 0.5))
                if (spans.Count > 0 && spans[^1].B == x) spans[^1] = (spans[^1].A, x + 1);
                else spans.Add((x, x + 1));
        if (spans.Count != 4) throw new InvalidDataException($"{name}: the label has {spans.Count} letters, not SORA's 4");
        var rows = Enumerable.Range(0, h).Where(y => Enumerable.Range(0, w).Any(x => f[y, x] > 0.5)).ToList();
        int top = rows[0], height = rows[^1] + 1 - top;
        var sora = spans.Select(p => Map(h, p.B - p.A + 2, (y, x) => f[y, p.A - 1 + x])).ToList();  // one column more each side: the letters' soft edge
        using var again = Render(h, w, sora.Select((g, i) => (g, spans[i].A - 1, 0)), s);
        double error = 0;
        for (var y = 0; y < h; ++y) for (var x = 0; x < w; ++x) error += Math.Abs(again[x, y].A - pic[bx + x, by + y].A);
        error /= h * w;
        Console.WriteLine($"{name}: SORA redrawn, mean alpha error {error:F2} of 255");
        if (error > SelfCheck) throw new InvalidDataException($"{name}: SORA redrawn from its yellow doesn't match the picture");
        var gap = Round(Enumerable.Range(0, 3).Average(i => spans[i + 1].A - spans[i].B));  // faces apart, as in SORA
        var at = spans[0].A;
        var placed = new List<(double[,], int, int)>();
        foreach (var (g, y) in new[] { (sora[2], 0), (sora[1], 0), (XGlyph(height, s), top), (sora[3], 0), (sora[0], 0) })
        {
            var soft = y != 0 ? 0 : 1;  // SORA's letters carry one soft column each side
            placed.Add((g, at - soft, y));
            at += g.GetLength(1) - 2 * soft + gap;
        }
        if (at - gap + Round(Shadow * s) > w) throw new InvalidDataException($"{name}: ROXAS doesn't fit the label sprite");
        using var label = Render(h, w, placed, s);
        for (var y = 0; y < h; ++y) for (var x = 0; x < w; ++x) pic[bx + x, by + Round(LabelShift * s) + y] = label[x, y];
    }

    void Counter()
    {
        var made = 0;
        foreach (var dir in Directory.GetDirectories(Path.Combine(data, "msn")).Where(d => File.Exists(Path.Combine(d, Mission))))
        {
            var lang = Path.GetFileName(dir);
            var rel = Path.Combine("remastered", "msn", lang, Mission, $"{lang.ToUpperInvariant()}_{Path.GetFileNameWithoutExtension(Mission)}_bar0.png");
            if (Source(rel) is not { } src) continue;
            using var pic = Image.Load<Rgba32>(src);
            Relabel(pic, lang);
            Save(pic, rel);
            ++made;
        }
        if (made == 0) throw new InvalidDataException("no counter picture found");
    }
}
