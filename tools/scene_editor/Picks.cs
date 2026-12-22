using System.Collections.Concurrent;
using System.Diagnostics;
using System.Drawing;
using System.Numerics;
using System.Windows.Forms;
using OpenKh.Kh2;

namespace SceneEditor;

// "Animation...": another of Sora's scene animations for Roxas, picked by its picture and shown on the stage at once.
class Picks : Form
{
    // What the window works on: which model of Roxas's, in which frames. Most: as far as this window has put lines.
    public record Job(string Scene, int World, bool Face, string Folder, int From, bool Cut, int To, int Most, int End);

    readonly Func<Job, Clip, string, string> put;  // the lines into the scene, and shown; what's wrong, or null
    readonly Action<Job> take, show;
    readonly TextBox search = new() { PlaceholderText = "Search: EEX000, a name...", Width = 150 };
    readonly ComboBox world = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 150 };
    readonly CheckBox loops = new() { Text = "Loops only", AutoSize = true, Margin = new(6, 5, 0, 0) };
    readonly NumericUpDown until = new() { Width = 70 };
    readonly ComboBox then = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 190 };
    readonly Label says = new() { AutoSize = true, MaximumSize = new(4 * Wide, 0), Margin = new(3, 6, 3, 6) };
    readonly Wall wall = new() { Dock = DockStyle.Fill };
    readonly System.Windows.Forms.Timer beat = new() { Interval = 1000 / Second };
    static Process maker;
    public static void StopMaking() { if (maker is { HasExited: false }) maker.Kill(); }  // the editor closes; the rest next time
    bool making;  // the pictures
    Job job;
    Clip main;       // the animation chosen, and the loop after it ("": none)
    string after;
    bool filling, looping;  // looping: the next click is the loop

    public Picks(Func<Job, Clip, string, string> put, Action<Job> take, Action<Job> show)
    {
        (this.put, this.take, this.show) = (put, take, show);
        names = new(NamesPath);  // a file from the other player may have come in
        FormBorderStyle = FormBorderStyle.SizableToolWindow;
        var area = Screen.PrimaryScreen.WorkingArea;
        StartPosition = FormStartPosition.Manual;
        ClientSize = new(4 * (Wide + 8) + SystemInformation.VerticalScrollBarWidth, area.Height - 60);
        Location = new(area.Right - Width, area.Top);
        FlowLayoutPanel Row(DockStyle dock, params Control[] items)
        {
            var row = new FlowLayoutPanel { Dock = dock, AutoSize = true };
            row.Controls.AddRange(items);
            return row;
        }
        Label Name(string text) => new() { Text = text, AutoSize = true, Margin = new(3, 6, 0, 0) };
        Button Button(string text, Action click)
        {
            var b = new Button { Text = text, AutoSize = true };
            b.Click += (_, _) => click();
            return b;
        }
        then.Items.AddRange(new object[] { "then he stands", "then he holds the last pose", "then another loop: click it" });
        Controls.Add(wall);
        Controls.Add(Row(DockStyle.Top, search, world, loops));
        Controls.Add(Row(DockStyle.Bottom, says));
        Controls.Add(Row(DockStyle.Bottom, Name("Until frame"), until, then, Button("Show again", () => show(job)), Button("Same as Sora", () => { main = null; take(job); Say(); })));
        search.TextChanged += (_, _) => Fill();
        world.SelectedIndexChanged += (_, _) => Fill();
        loops.CheckedChanged += (_, _) => Fill();
        until.ValueChanged += (_, _) => { if (!filling) { job = job with { To = (int)until.Value, Most = Math.Max(job.Most, (int)until.Value) }; Put(); } };
        then.SelectedIndexChanged += (_, _) =>
        {
            if (filling) return;
            looping = loops.Checked = then.SelectedIndex == 2;
            if (looping) { Say(); return; }
            after = then.SelectedIndex == 0 ? Clip.Standing[job.Folder] : "";
            Put();
        };
        wall.Picked += c =>
        {
            if (looping && main != null) (after, looping, loops.Checked) = (c.Path, false, false); else main = c;
            Put();
        };
        wall.Asked += Rename;
        beat.Tick += (_, _) =>
        {
            if (making && maker.HasExited) { making = false; Fill(); }
            wall.Invalidate();
        };
        beat.Start();
        FormClosed += (_, _) => { beat.Dispose(); wall.Clear(); };
    }

    // Opens on a job; has: the lines already there.
    public void Work(Job now, Play[] has)
    {
        bool first = job == null;
        (job, filling, looping) = (now, true, false);
        Text = $"Roxas's animation from frame {job.From}{(job.Face ? ", close-up" : "")}: click one";
        main = has.Length == 0 ? null : Clip.Find(job.Folder, has[0].Path);
        after = has.Length > 1 ? has[1].Path : main != null && Play.Over(main, job.From, job.To, job.Cut) < job.To ? "" : Clip.Standing[job.Folder];
        then.SelectedIndex = after == "" ? 1 : after == Clip.Standing[job.Folder] ? 0 : 2;
        (until.Minimum, until.Maximum) = (1, 40000);
        (until.Value, until.Minimum, until.Maximum) = (job.To, job.From + 1, job.End);
        var worlds = Clip.Of(job.Folder).Select(c => c.World).Distinct().OrderBy(Order).ToArray();
        if (first)
        {
            world.Items.Add("All worlds");
            world.Items.AddRange(worlds.Select(NameOf).ToArray());
            (world.Tag, world.SelectedIndex) = (worlds, 0);
        }
        loops.Checked = false;
        filling = false;
        Fill();
        Say();
        if (Clip.Of(job.Folder).All(c => File.Exists(Picture(c)))) return;
        if (maker is null or { HasExited: true }) maker = Process.Start(new ProcessStartInfo(Environment.ProcessPath, $"--anims {job.Folder}") { CreateNoWindow = true });
        making = true;
    }

    static string NameOf(string world) => Array.IndexOf(Constants.WorldIds, world) is >= 0 and var i ? Constants.WorldNames[i] : "In many worlds";
    int Order(string world) => Array.IndexOf(Constants.WorldIds, world) is var i && i < 0 ? -2 : i == job.World ? -1 : i;  // the common ones, then the scene's world

    void Fill()
    {
        if (filling) return;
        var words = search.Text.ToUpperInvariant().Split(' ', StringSplitOptions.RemoveEmptyEntries);
        wall.Show(Clip.Of(job.Folder).Where(c => (!loops.Checked || c.Loops) && (world.SelectedIndex <= 0 || c.World == ((string[])world.Tag)[world.SelectedIndex - 1])
            && words.All($"{c.Name} {names.Of(c)}".ToUpperInvariant().Contains)).OrderBy(c => Order(c.World)).ThenBy(c => c.Name).ToArray(), main);
    }

    void Put()
    {
        if (main == null) return;
        Say(put(job, main, after));
        wall.Mark(main);
    }

    void Say(string wrong = null) => (says.ForeColor, says.Text) = (wrong == null ? ForeColor : Color.Firebrick, wrong ?? (main == null ? "He does what Sora does. Right-click an animation to give it a name."
        : looping ? "Click the loop he goes into."
        : $"{Called(main)}, {main.Frames / 30:0.0} s, {(main.Loops ? "over and over" : Play.Over(main, job.From, job.To, job.Cut) == job.To ? "which fills the time" : after == "" ? "then he holds the last pose" : $"then {(after == Clip.Standing[job.Folder] ? "he stands" : Called(Clip.Find(job.Folder, after)))}")}, up to frame {job.To}. From there he does what Sora does again."));

    static readonly string NamesPath = Path.Combine(Program.Home, "names.txt");
    static Names names = new(NamesPath);
    public static string Called(Clip c) => names.Of(c) is { Length: > 0 } name ? $"{name} ({c.Name})" : c.Name;

    // Enter or a click elsewhere keeps the name, Esc doesn't.
    void Rename(Clip c, Point at)
    {
        var box = new ToolStripTextBox { Text = names.Of(c), MaxLength = 40, AutoSize = false, Width = 260 };
        var menu = new ContextMenuStrip { ShowImageMargin = false };
        menu.Items.AddRange(new ToolStripItem[] { new ToolStripLabel($"Your name for {c.Name}, then Enter (empty: only the ID)"), box });
        box.KeyDown += (_, e) =>
        {
            if (e.KeyCode != Keys.Enter) return;
            e.SuppressKeyPress = true;
            menu.Close(ToolStripDropDownCloseReason.ItemClicked);
        };
        menu.Closed += (_, e) =>
        {
            if (e.CloseReason != ToolStripDropDownCloseReason.Keyboard && box.Text != names.Of(c))
                try { names.Give(c, box.Text); Say(); }
                catch (Exception x) when (x is IOException or UnauthorizedAccessException) { Say($"The name isn't saved: {x.Message}"); }
            BeginInvoke(menu.Dispose);
        };
        menu.Show(wall, at);
        box.Focus();
        box.SelectAll();
    }

    // The moving pictures, as many as fit in a row; only those in sight are loaded.
    class Wall : Panel
    {
        Clip[] all = Array.Empty<Clip>();
        Clip marked;
        readonly Dictionary<Clip, Bitmap> pictures = new();
        readonly Stopwatch clock = Stopwatch.StartNew();
        Dictionary<string, int> far = new();  // how far one carries him, in game units: Sora is about 170 high
        public event Action<Clip> Picked = _ => { };
        public event Action<Clip, Point> Asked = (_, _) => { };  // right-clicked
        readonly Font bold;
        readonly StringFormat line = new(StringFormatFlags.NoWrap) { Trimming = StringTrimming.EllipsisCharacter };
        public Wall() => (DoubleBuffered, AutoScroll, bold) = (true, true, new(Font, FontStyle.Bold));
        int Across => Math.Max(1, ClientSize.Width / (Wide + 8));
        Rectangle Cell(int i) => new(i % Across * (Wide + 8) + 4, i / Across * (High + Under + 8) + 4, Wide, High + Under);

        public void Show(Clip[] clips, Clip mark)
        {
            (all, marked) = (clips, mark);
            if (clips.Length > 0 && File.Exists(Far(clips[0].Folder))) far = File.ReadAllLines(Far(clips[0].Folder)).Select(l => l.Split(' ')).DistinctBy(w => w[0]).ToDictionary(w => w[0], w => int.Parse(w[1]));
            Lay();
            AutoScrollPosition = new(0, Math.Max(0, Cell(Math.Max(0, Array.IndexOf(all, mark))).Y - High));
            Invalidate();
        }
        public void Clear()
        {
            foreach (var p in pictures.Values) p.Dispose();
            pictures.Clear();
        }
        public void Mark(Clip mark) { marked = mark; Invalidate(); }
        void Lay() => AutoScrollMinSize = new(0, (all.Length + Across - 1) / Across * (High + Under + 8) + 8);
        protected override void OnResize(EventArgs e) { base.OnResize(e); Lay(); Invalidate(); }
        protected override void OnScroll(ScrollEventArgs e) { base.OnScroll(e); Invalidate(); }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.InterpolationMode = System.Drawing.Drawing2D.InterpolationMode.NearestNeighbor;  // drawn at their own size
            Rectangle Now(int i) { var c = Cell(i); c.Offset(AutoScrollPosition); return c; }
            var seen = Enumerable.Range(0, all.Length).Where(i => Now(i).IntersectsWith(ClientRectangle)).ToArray();
            foreach (var c in pictures.Keys.Except(seen.Select(i => all[i])).ToArray())  // some MB each
            {
                pictures[c].Dispose();
                pictures.Remove(c);
            }
            long start = clock.ElapsedMilliseconds;
            foreach (int i in seen)
            {
                var (c, cell) = (all[i], Now(i));
                if (c == marked) g.FillRectangle(Brushes.LightGreen, Rectangle.Inflate(cell, 4, 4));
                bool made = File.Exists(Picture(c));
                if (!pictures.TryGetValue(c, out var picture) && made && clock.ElapsedMilliseconds < start + 60)  // the rest at the next beat
                    using (var file = Image.FromStream(new MemoryStream(File.ReadAllBytes(Picture(c))))) pictures[c] = picture = new(file);
                int shots = Shots(c), k = Math.Min((int)(start * Second / 1000 % (shots + (c.Loops ? 0 : Second))), shots - 1);  // its last pose for a second
                if (picture != null) g.DrawImage(picture, new Rectangle(cell.X, cell.Y, Wide, High), new Rectangle(k % Row * Wide, k / Row * High, Wide, High), GraphicsUnit.Pixel);
                else if (!made) g.DrawString("Being made...", Font, Brushes.Gray, cell.X + 45, cell.Y + 90);
                int down = cell.Y + High + 3;
                if (names.Of(c) is { Length: > 0 } name)
                {
                    g.DrawString(name, bold, Brushes.Black, new RectangleF(cell.X, down, Wide, bold.Height), line);
                    down += bold.Height;
                }
                g.DrawString($"{c.Name}   {c.Frames / 30:0.0} s\n{(c.Loops ? "loops" : "")}{(far.TryGetValue(c.Path, out int away) && away >= 60 ? $"{(c.Loops ? ", " : "")}goes {away} away" : "")}", Font, Brushes.Black, cell.X, down);
            }
        }
        protected override void OnMouseDown(MouseEventArgs e)
        {
            base.OnMouseDown(e);
            Focus();  // for the wheel
            var at = new Point(e.X, e.Y - AutoScrollPosition.Y);
            int i = Enumerable.Range(0, all.Length).FirstOrDefault(i => Cell(i).Contains(at), -1);
            if (i >= 0 && e.Button == MouseButtons.Left) Picked(all[i]);
            if (i >= 0 && e.Button == MouseButtons.Right) Asked(all[i], e.Location);
        }
    }

    static readonly string Folder = Path.Combine(Program.Home, "pictures", "anims");  // the game's pictures: not in git
    static string Far(string folder) => Path.Combine(Folder, folder, "far.txt");
    static string Picture(Clip c) => Path.Combine(Folder, c.Folder, $"{c.World}_{c.Name}.jpg");
    const int Wide = 165, High = 200, Under = 52;
    const int Row = 8, Second = 10;  // in a picture's file: poses in a row, and for a second
    static int Shots(Clip c) => Math.Max(1, (int)MathF.Ceiling(c.Frames * Second / 30) + (c.Loops ? 0 : 1));  // a loop's last pose is its first

    // --anims: the pictures that aren't there yet, in the list's order: the model `first` and the ones for many worlds before the others.
    public static int Make(Stage stage, Scene any, string first)
    {
        var todo = Clip.Standing.Keys.OrderBy(f => f != first).SelectMany(f => Clip.Of(f).OrderBy(c => c.World != "ex")).Where(c => !File.Exists(Picture(c))).ToArray();
        foreach (var f in Clip.Standing.Keys) Directory.CreateDirectory(Path.Combine(Folder, f));
        var models = Clip.Standing.Keys.ToDictionary(f => f, f => File.ReadAllBytes(Path.Combine(Program.Folders.Data, "obj", f + ".mdlx")));
        var ready = new BlockingCollection<(Clip Clip, Matrix4x4[][] Poses)>(16);
        Task.Run(() =>
        {
            Parallel.ForEach(Partitioner.Create(todo, EnumerablePartitionerOptions.NoBuffering), new() { MaxDegreeOfParallelism = Math.Max(1, Environment.ProcessorCount / 2) }, c =>
            {
                try
                {
                    var motion = new Ps2Motion(new MemoryStream(File.ReadAllBytes(c.File)), new MemoryStream(models[c.Folder]));
                    ready.Add((c, Enumerable.Range(0, Shots(c)).Select(i => motion.At(Math.Min(i * 30f / Second, motion.End))).ToArray()));
                }
                catch (Exception e) { Console.WriteLine($"{c.Path} for {c.Folder}: {e.Message}"); }
            });
            ready.CompleteAdding();
        });
        int made = 0;
        stage.BeforeFrame = () =>
        {
            if (made == 0) stage.Load(any);
            stage.Scene = null;
            if (!ready.TryTake(out var now, -1)) { Console.WriteLine($"{made} pictures made"); stage.Exit(); return; }
            using (var sheet = stage.Sheet(now.Clip.Folder, now.Poses, Wide, High, Row)) sheet.Save(Picture(now.Clip) + ".part", System.Drawing.Imaging.ImageFormat.Jpeg);
            var (a, b) = (Play.Body(now.Poses[0]), Play.Body(now.Poses[^1]));
            File.AppendAllText(Far(now.Clip.Folder), $"{now.Clip.Path} {new Vector2(a.Side - b.Side, a.Forward - b.Forward).Length():0}\n");
            File.Move(Picture(now.Clip) + ".part", Picture(now.Clip), true);  // last, and never half a picture: it can be stopped
            ++made;
        };
        stage.Run();
        return 0;
    }
}

// Your own names for the animations, in names.txt, a line "model animation name". For this tool's list only: the lines it
// writes and the game know the ID. Per model: one ID can be two different movements on his body and his close-up model.
class Names
{
    readonly string path;
    readonly SortedDictionary<string, string> all = new(StringComparer.Ordinal);
    public Names(string path)
    {
        this.path = path;
        if (!File.Exists(path)) return;
        foreach (var line in File.ReadAllLines(path))
            if (!line.StartsWith('#') && line.Split(' ', 3, StringSplitOptions.RemoveEmptyEntries) is [var model, var id, var name]) all[$"{model} {id}"] = name.Trim();
    }
    public string Of(Clip c) => all.GetValueOrDefault($"{c.Folder} {c.Path}", "");
    public void Give(Clip c, string name)  // "": none again
    {
        name = string.Join(' ', name.Split((char[])null, StringSplitOptions.RemoveEmptyEntries));
        if (name == "") all.Remove($"{c.Folder} {c.Path}"); else all[$"{c.Folder} {c.Path}"] = name;
        File.WriteAllLines(path + ".part", all.Select(n => $"{n.Key} {n.Value}").Prepend("# Your names for the animations in the cutscene editor's list: model, animation, name."));
        File.Move(path + ".part", path, true);
    }
}
