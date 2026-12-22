using System.Drawing;
using System.Text.Json;
using System.Windows.Forms;
using OpenKh.Kh2;

namespace SceneEditor;

// Many scenes at once, by picture: for each a row per shot and three ways to have it; a click on one saves it.
// Two kinds: spots (where Roxas stands in someone) and closeups (who a scene's close-ups show).
public record Way(string Name, string Says, string[] Lines);
public record Page(string Scene, string Title, int[] Frames, Way[] Ways)
{
    static readonly string Folder = Path.Combine(Program.Home, "pictures");  // the game's pictures: not in git
    public static Page[] All(string kind) => !Directory.Exists(Path.Combine(Folder, kind)) ? Array.Empty<Page>()
        : Directory.GetFiles(Path.Combine(Folder, kind), "*.json").Select(f => JsonSerializer.Deserialize<Page>(File.ReadAllText(f))).ToArray();
    public string Picture(string kind, int frame, int way) => Path.Combine(Folder, kind, $"{Scene}_{frame}_{way}.jpg");
    public void Save(string kind) => File.WriteAllText(Path.Combine(Folder, kind, Scene + ".json"), JsonSerializer.Serialize(this));

    // Once all its pictures are there. Close-ups: only the shots where the ways look different, four at most; none: no page.
    void Finish(string kind)
    {
        Color[] Small(int frame, int way)
        {
            using var all = new Bitmap(Picture(kind, frame, way));
            using var few = new Bitmap(all, 64, 39);
            return Enumerable.Range(0, 64 * 39).Select(i => few.GetPixel(i % 64, i / 64)).ToArray();
        }
        bool Differ(int frame)  // in 1 of 100 spots or more
        {
            var first = Small(frame, 0);
            return Enumerable.Range(1, Ways.Length - 1).Any(w => Small(frame, w).Zip(first).Count(p => Math.Abs(p.First.R - p.Second.R) + Math.Abs(p.First.G - p.Second.G) + Math.Abs(p.First.B - p.Second.B) > 60) >= 25);
        }
        var show = kind == "spots" ? Frames : Frames.Where(Differ).Take(4).Order().ToArray();
        foreach (int frame in Frames.Except(show))
            for (int w = 0; w < Ways.Length; ++w) File.Delete(Picture(kind, frame, w));
        if (show.Length > 0) (this with { Frames = show }).Save(kind); else File.Delete(Path.Combine(Folder, kind, Scene + ".json"));
    }

    // A way's lines put into the scene's own: a spot changes Roxas's place only, a close-up pick the pick only.
    public static SceneLines Choose(string kind, SceneLines now, Way way)
    {
        var (to, picked) = (now.Copy(), MovesFile.Of(way.Lines));
        if (kind == "closeups") { to.CloseUps = picked.CloseUps; return to; }
        to.Whole.Remove("roxas");
        if (picked.Whole.TryGetValue("roxas", out var move)) to.Whole["roxas"] = move;
        to.Shots.RemoveAll(s => s.Who == "roxas");
        to.Shots.AddRange(picked.Shots.Where(s => s.Who == "roxas"));
        return to;
    }

    // --pictures: the pages of the scenes still to decide, one picture a frame drawn.
    public static int Make(Stage stage, List<Scene> some, Func<Scene, SceneLines> linesOf, Func<string, Scene, bool> wanted)
    {
        foreach (var kind in new[] { "spots", "closeups" }) Directory.CreateDirectory(Path.Combine(Folder, kind));
        var jobs = new Queue<(string Kind, Page Page, int Frame, int Way, SceneLines Lines)>();
        int next = 0;
        stage.BeforeFrame = () =>
        {
            while (jobs.Count == 0)
            {
                if (next == some.Count) { stage.Exit(); return; }
                var s = some[next++];
                if (!wanted("spots", s) && !wanted("closeups", s)) continue;
                stage.Load(s);
                var (checker, now) = (stage.Check(s), linesOf(s));
                foreach (var (kind, page) in new[] { ("spots", wanted("spots", s) ? Spots(stage, s, checker, now) : null), ("closeups", wanted("closeups", s) ? CloseUps(s, checker) : null) })
                    if (page != null)
                        foreach (int frame in page.Frames)
                            for (int w = 0; w < page.Ways.Length; ++w) jobs.Enqueue((kind, page, frame, w, Choose(kind, now, page.Ways[w])));
                Console.WriteLine($"{s.Name}: {jobs.Count} pictures");
            }
            (stage.Frame, stage.Moves) = (jobs.Peek().Frame, jobs.Peek().Lines);
        };
        stage.Drawn = _ =>
        {
            if (!jobs.TryDequeue(out var j)) return;
            stage.SavePicture(j.Page.Picture(j.Kind, j.Frame, j.Way), 640);
            if (!jobs.TryPeek(out var then) || then.Page != j.Page) j.Page.Finish(j.Kind);
        };
        stage.Run();
        return 0;
    }

    static string Name(Scene s) => $"{Constants.WorldNames[s.World]}, {s.Name}";

    static Page Spots(Stage stage, Scene s, Checker checker, SceneLines now)
    {
        var found = checker.Overlaps(now);
        var shots = s.Shots().Where(q => found.Any(o => o.Frame >= q.From && o.Frame < q.To)).ToArray();
        if (shots.Length == 0) return null;
        Way Way(string name, SceneLines m)
        {
            var left = checker.Overlaps(m);
            return new(name, left.Count == 0 ? "Roxas stands in nobody" : $"Roxas stands in {string.Join(", ", left.Select(o => Editor.NameOf(o.Who)).Distinct())} for {left.Count * checker.Step:0.#} s", m.Lines(s.Name).ToArray());
        }
        var (here, all) = (now.Copy(), now.Copy());
        var spot = checker.Suggest(now, shots, stage.Blocked);
        foreach (var q in shots) { here.Shots.RemoveAll(l => l.Has("roxas", q.From)); here.Shots.Add(new("roxas", q.From, q.To, spot)); }
        all.Whole["roxas"] = checker.Suggest(now, null, stage.Blocked);
        return new(s.Name, $"{Name(s)}: {shots.Length} of {s.Shots().Count()} shots, each at its worst",
            shots.Select(q => found.Where(o => o.Frame >= q.From && o.Frame < q.To).MaxBy(o => o.Share).Frame).ToArray(),
            new[] { Way("As it is now", now), Way(shots.Length == 1 ? "Moved in this shot" : "Moved in these shots", here), Way("Moved in the whole scene", all) });
    }

    static Page CloseUps(Scene s, Checker checker)
    {
        var shots = s.Shots().Select(q => checker.CloseUps(q.From, q.To)).Where(f => f.Count > 0).ToArray();
        if (shots.Length == 0) return null;  // his close-up is never on camera: nothing to choose
        return new(s.Name, $"{Name(s)}: {shots.Length} close-up shot{(shots.Length == 1 ? "" : "s")}{(shots.Length > 4 ? ", four of them here" : "")}",
            shots.OrderByDescending(f => f.Count).Take(8).Select(f => f[f.Count / 2]).ToArray(),
            new Way[] { new("Both", "", Array.Empty<string>()), new("Sora only", "", new[] { $"{s.Name} closeup sora" }), new("Roxas only", "", new[] { $"{s.Name} closeup roxas" }) });
    }
}

class Review : Form
{
    readonly string kind;
    readonly Page[] pages;
    readonly Dictionary<string, int> chosen = new();
    readonly Action<Page, int> choose;
    readonly TableLayoutPanel table = new() { Dock = DockStyle.Fill, AutoScroll = true, ColumnCount = 3, Padding = new(0, 0, SystemInformation.VerticalScrollBarWidth, 0) };
    readonly Label title = new() { Dock = DockStyle.Top, Height = 28, Font = new(SystemFonts.DefaultFont.FontFamily, 12), Padding = new(6, 4, 0, 0) };
    int at;

    // choose: saves a page's way; adjust: opens its scene in the editor.
    public Review(string kind, Page[] pages, Action<Page, int> choose, Action<Page> adjust)
    {
        (this.kind, this.pages, this.choose) = (kind, pages, choose);
        Text = kind == "spots" ? "Suggested spots: click the picture you like best" : "Close-ups: click the picture you like best";
        var area = Screen.PrimaryScreen.WorkingArea;
        ClientSize = new(Math.Min(1560, area.Width - 40), Math.Min(980, area.Height - 60));
        StartPosition = FormStartPosition.CenterScreen;
        var row = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true };
        foreach (var (text, click) in new (string, Action)[] { ("Adjust in the editor", () => { WindowState = FormWindowState.Minimized; adjust(pages[at]); }), ("Back", () => Go(-1)), ("Skip", () => Go(1)) })
        {
            var b = new Button { Text = text, AutoSize = true };
            b.Click += (_, _) => click();
            row.Controls.Add(b);
        }
        row.Controls.Add(new Label { Text = "Keys: 1, 2 or 3 chooses, Left goes back, Right skips", AutoSize = true, Margin = new(12, 8, 0, 0) });
        Controls.Add(table);
        Controls.Add(title);
        Controls.Add(row);
        ResizeEnd += (_, _) => Fill();
        Shown += (_, _) => Fill();
    }

    void Go(int by) { at = Math.Clamp(at + by, 0, pages.Length - 1); Fill(); }
    void Pick(int way) { choose(pages[at], way); chosen[pages[at].Scene] = way; Go(1); }

    protected override bool ProcessCmdKey(ref Message m, Keys key)  // before a button takes the arrows
    {
        if (key is >= Keys.D1 and <= Keys.D3) Pick(key - Keys.D1);
        else if (key is >= Keys.NumPad1 and <= Keys.NumPad3) Pick(key - Keys.NumPad1);
        else if (key is Keys.Left or Keys.Right) Go(key == Keys.Left ? -1 : 1);
        else return base.ProcessCmdKey(ref m, key);
        return true;
    }

    void Fill()
    {
        var page = pages[at];
        int picked = chosen.GetValueOrDefault(page.Scene, -1);
        title.Text = $"{at + 1} of {pages.Length}   {page.Title}{(picked < 0 ? "" : $"   (saved: {page.Ways[picked].Name})")}";
        table.SuspendLayout();
        foreach (var c in table.Controls.Cast<Control>().ToArray()) { (c as PictureBox)?.Image?.Dispose(); c.Dispose(); }
        table.Controls.Clear();
        table.AutoScrollPosition = default;
        table.RowStyles.Clear();
        int wide = (ClientSize.Width - 2 * SystemInformation.VerticalScrollBarWidth) / 3 - 8;
        for (int w = 0; w < page.Ways.Length; ++w)
        {
            int way = w;
            var head = new Label { Text = $"{w + 1}. {page.Ways[w].Name}\n{page.Ways[w].Says}", AutoSize = false, Size = new(wide, 36), BackColor = w == picked ? Color.LightGreen : BackColor };
            table.Controls.Add(head, w, 0);
            for (int i = 0; i < page.Frames.Length; ++i)
            {
                var file = page.Picture(kind, page.Frames[i], w);
                var box = new PictureBox { Size = new(wide, wide * 390 / 640), SizeMode = PictureBoxSizeMode.Zoom, Cursor = Cursors.Hand };
                if (File.Exists(file)) box.Image = Image.FromStream(new MemoryStream(File.ReadAllBytes(file)));
                box.Click += (_, _) => Pick(way);
                table.Controls.Add(box, w, i + 1);
            }
        }
        table.ResumeLayout();
    }
}
