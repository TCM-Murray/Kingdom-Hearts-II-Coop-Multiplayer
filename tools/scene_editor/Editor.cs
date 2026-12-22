using System.Diagnostics;
using System.Numerics;
using System.Windows.Forms;
using OpenKh.Kh2;

namespace SceneEditor;

// The panel beside the stage: pick a scene, drag the timeline, move a character, save.
class Editor : Form
{
    static readonly string MovesPath = Path.Combine(Program.Repo, "openkh_mod", "cutscene_moves.txt");
    static readonly string CheckedPath = Path.Combine(Program.Repo, "tools", "scene_editor", "checked.txt");
    static readonly string InstalledPath = Path.Combine(Program.OpenKh, "mod", "kh2", "dll", "cutscene_moves.txt");
    static readonly Dictionary<string, string> Known = new()
    {
        ["roxas"] = "Roxas", ["sora"] = "Sora", ["P_EX020"] = "Donald", ["P_EX030"] = "Goofy",
        ["H_ZZ020"] = "Donald, close-up", ["H_ZZ030"] = "Goofy, close-up",
    };

    readonly Stage stage;
    readonly List<Scene> scenes;
    readonly MovesFile file = new(MovesPath);
    readonly HashSet<string> looked = new(File.Exists(CheckedPath) ? File.ReadAllLines(CheckedPath) : Array.Empty<string>());
    readonly ComboBox filter = new() { DropDownStyle = ComboBoxStyle.DropDownList, Dock = DockStyle.Top };
    readonly TextBox search = new() { PlaceholderText = "Search: tt_event_802, P_EX030...", Dock = DockStyle.Top };
    readonly ListBox list = new() { Dock = DockStyle.Fill, IntegralHeight = false, FormattingEnabled = true };
    readonly TrackBar time = new() { Dock = DockStyle.Top, TickStyle = TickStyle.None, LargeChange = 30 };
    readonly Label where = new() { Dock = DockStyle.Top, Height = 22 };
    readonly ComboBox who = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 230 };
    readonly NumericUpDown[] boxes = Enumerable.Range(0, 4).Select(i => new NumericUpDown
        { Minimum = i == 3 ? -360 : -5000, Maximum = i == 3 ? 360 : 5000, Increment = 5, Width = 80 }).ToArray();
    readonly CheckBox free = new() { Text = "Free camera (W A S D, Q E, arrows)", AutoSize = true };
    readonly CheckBox fine = new() { Text = "This scene looks right", AutoSize = true };
    readonly Label note = new() { AutoSize = true, MaximumSize = new(420, 0) };
    readonly Stopwatch clock = Stopwatch.StartNew();
    bool playing, filling, changed;
    double at;

    public static int Run(string[] args)
    {
        if (args.FirstOrDefault() == "--check") return Check();
        var work = Path.Combine(Path.GetTempPath(), "scene_editor");  // OpenKH writes its config and log where it runs
        Directory.CreateDirectory(work);
        var output = args.Length > 3 ? Path.GetFullPath(args[3]) : "";
        Environment.CurrentDirectory = work;
        OpenKh.Game.Config.DebugMode = false;
        OpenKh.Game.Config.ResolutionBoost = 2;

        using var rows = File.OpenRead(Path.Combine(Program.OpenKh, "data", "kh2", "00objentry.bin"));
        var names = Objentry.Read(rows).ToDictionary(o => (int)o.ObjectId, o => o.ModelName);
        var scenes = Scene.All(Path.Combine(Program.OpenKh, "data", "kh2", "ard", "us"), names);
        Console.WriteLine($"{scenes.Count} scenes with Sora, {scenes.Count(s => s.InSomeone != "")} where Roxas may stand in someone, {scenes.Count(CloseUp)} with a close-up of Sora");
        using var stage = new Stage(Program.OpenKh);
        if (args.FirstOrDefault() == "--shot")
        {
            var frames = new Queue<int>(args[2].Split(',').Select(int.Parse));
            var moves = new MovesFile(MovesPath);
            stage.BeforeFrame = () =>
            {
                if (stage.Scene == null) { stage.Load(scenes.First(s => s.Name == args[1])); stage.Moves = moves.Of(args[1]); }
                if (frames.Count == 0) stage.Exit(); else stage.Frame = frames.Peek();
            };
            stage.Drawn = s =>
            {
                if (frames.Count == 0) return;
                s.SavePicture($"{output}_{frames.Dequeue()}.png");
                Console.WriteLine($"frame {s.Frame}: {s.Where("roxas")}; {s.Where("P_EX030")}; {s.Where("P_EX020")}");
            };
            stage.Run();
            return 0;
        }
        Application.EnableVisualStyles();
        using var form = new Editor(stage, scenes);
        form.Show();
        stage.BeforeFrame = form.Tick;
        stage.Run();
        return 0;
    }

    // Where the bench saw the DLL put Roxas and Goofy (cutscene_moves, 2026-12-22), and the file kept as it was.
    static int Check()
    {
        void Same(Vector3 got, float x, float y, float z)
        {
            if (Vector3.Distance(got, new(x, y, z)) > 1.5f) throw new Exception($"{got} instead of ({x}, {y}, {z})");
        }
        Same(Placing.Automatic.Place(new(-39, 0, -69), 0).At, 51, 0, -69);
        Same(new Placing(-80, 60, 40, 45).Place(new(-39, 0, -69), 0).At, -119, -40, -9);
        Same(new Placing(0, 100, 0, 0).Place(new(74, 0, -86), -10).At, 57, 0, 12);
        var path = Path.GetTempFileName();
        File.WriteAllText(path, "# note\na roxas 1 2 3 4\nb sora 5 6 7 8\n");
        var f = new MovesFile(path);
        f.Save("a", new Dictionary<string, Placing> { ["P_EX030"] = new(0, 1.5f, 0, -10) });
        f.Save("c", new Dictionary<string, Placing> { ["roxas"] = new(90, 0, 0, 0) });
        var text = File.ReadAllText(path);
        File.Delete(path);
        if (text != "# note\na P_EX030 0 1.5 0 -10\nb sora 5 6 7 8\nc roxas 90 0 0 0\n") throw new Exception(text);
        Console.WriteLine("check: OK");
        return 0;
    }

    Editor(Stage stage, List<Scene> scenes)
    {
        (this.stage, this.scenes) = (stage, scenes);
        Text = "Cutscene editor";
        ClientSize = new(460, 860);
        StartPosition = FormStartPosition.Manual;
        Location = new(10, 10);
        KeyPreview = true;

        Button Button(string text, Action click)
        {
            var b = new Button { Text = text, AutoSize = true };
            b.Click += (_, _) => click();
            return b;
        }
        FlowLayoutPanel Row(params Control[] items)
        {
            var row = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true };
            row.Controls.AddRange(items);
            return row;
        }
        Label Name(string text) => new() { Text = text, AutoSize = true, Margin = new(3, 6, 0, 0) };

        filter.Items.AddRange(new object[] { "Roxas may stand in someone, not looked at", "Not looked at", "Moved by hand", "Looks right", "Close-ups of Sora", "All with Sora" });
        list.Format += (_, e) => e.Value = Describe((Scene)e.ListItem);
        filter.SelectedIndexChanged += (_, _) => Fill();
        search.TextChanged += (_, _) => Fill();
        list.SelectedIndexChanged += (_, _) => { if (!filling && list.SelectedItem is Scene s && s != stage.Scene) Open(s); };
        time.ValueChanged += (_, _) => { if (!filling) { at = time.Value; playing = false; } };
        who.SelectedIndexChanged += (_, _) => ShowMove();
        foreach (var b in boxes) b.ValueChanged += (_, _) => Moved();
        free.CheckedChanged += (_, _) => stage.FreeCamera = free.Checked;
        fine.CheckedChanged += (_, _) =>
        {
            if (filling || stage.Scene == null) return;
            if (fine.Checked) looked.Add(stage.Scene.Name); else looked.Remove(stage.Scene.Name);
            File.WriteAllLines(CheckedPath, looked.Order());
        };
        FormClosing += (_, e) => { e.Cancel = !MayLeave(); if (!e.Cancel) stage.Exit(); };

        Controls.Add(list);
        Controls.Add(search);
        Controls.Add(filter);
        // Bottom rows stack upwards: the last one added is the lowest.
        var bottom = new Panel { Dock = DockStyle.Bottom, Height = 330 };
        bottom.Controls.Add(Row(note));
        bottom.Controls.Add(Row(Name("Character"), who));
        bottom.Controls.Add(Row(Name("Side"), boxes[0], Name("Forward"), boxes[1]));
        bottom.Controls.Add(Row(Name("Up"), boxes[2], Name("Turn"), boxes[3], Button("Back to automatic", () => { stage.Moves.Remove(Who); changed = true; ShowMove(); })));
        bottom.Controls.Add(Row(free));
        bottom.Controls.Add(Row(fine, Button("Save", Save)));
        bottom.Controls.Add(Row(Button("Play / pause", () => playing = !playing), Button("<", () => Step(-1)), Button(">", () => Step(1)),
            Button("Shot before", () => Cut(-1)), Button("Next shot", () => Cut(1))));
        bottom.Controls.Add(where);
        bottom.Controls.Add(time);
        Controls.Add(bottom);
        filter.SelectedIndex = 0;
    }

    string Who => ((KeyValuePair<string, string>)who.SelectedItem).Key;

    string Describe(Scene s) => $"{s.Name}  ({s.Room})" + (file.Of(s.Name).Count > 0 ? "  moved" : looked.Contains(s.Name) ? "  right" : "")
        + (s.InSomeone != "" ? "  in " + string.Join(", ", s.InSomeone.Split(' ').Select(n => Known.GetValueOrDefault(n, n))) : "");

    static bool CloseUp(Scene s) => s.Actors.Values.Any(n => Scene.IsSora(n) && Scene.IsCloseUp(n));

    void Fill()
    {
        filling = true;
        var moved = file.Scenes();
        bool Fits(Scene s) => filter.SelectedIndex switch
        {
            0 => s.InSomeone != "" && !moved.Contains(s.Name) && !looked.Contains(s.Name),
            1 => !moved.Contains(s.Name) && !looked.Contains(s.Name),
            2 => moved.Contains(s.Name),
            3 => looked.Contains(s.Name),
            4 => CloseUp(s),
            _ => true,
        };
        var show = scenes.Where(s => Fits(s) && (search.Text == "" || s.Name.Contains(search.Text, StringComparison.OrdinalIgnoreCase)
            || s.Actors.Values.Any(n => n.Contains(search.Text, StringComparison.OrdinalIgnoreCase)))).ToArray();
        list.BeginUpdate();
        list.Items.Clear();
        list.Items.AddRange(show);
        list.SelectedItem = stage.Scene;
        list.EndUpdate();
        Text = $"Cutscene editor: {show.Length} scenes";
        filling = false;
    }

    // False: stay here, the changes aren't saved.
    bool MayLeave()
    {
        if (!changed) return true;
        var answer = MessageBox.Show(this, $"Save the changes to {stage.Scene.Name}?", Text, MessageBoxButtons.YesNoCancel);
        if (answer == DialogResult.Yes) Save();
        return answer != DialogResult.Cancel;
    }

    void Open(Scene s)
    {
        if (!MayLeave()) { filling = true; list.SelectedItem = stage.Scene; filling = false; return; }
        UseWaitCursor = true;
        stage.Load(s);
        UseWaitCursor = false;
        stage.Moves = file.Of(s.Name);
        changed = false;
        filling = true;
        (time.Maximum, time.Value, at, playing) = (Math.Max(1, s.End - 1), 0, 0, false);
        fine.Checked = looked.Contains(s.Name);
        who.DisplayMember = "Value";
        who.Items.Clear();
        foreach (var n in new[] { "roxas", "sora" }.Concat(s.Actors.Values.Where(n => !Scene.IsSora(n) && !Scene.IsKeyblade(n)).Distinct().Order()))
            who.Items.Add(KeyValuePair.Create(n, Known.TryGetValue(n, out var k) ? $"{k} ({n})" : n));
        filling = false;
        who.SelectedIndex = 0;
        note.Text = s.Actors.Any(a => Scene.IsSora(a.Value) && s.OnPath(a.Key))
            ? "Sora follows a path in part of this scene. This tool doesn't draw paths, and the mod leaves Roxas behind there: only trust the shots without it." : "";
    }

    void ShowMove()
    {
        if (filling || who.SelectedItem == null) return;
        filling = true;
        var m = stage.Moves.GetValueOrDefault(Who, Who == "roxas" ? Placing.Automatic : Placing.None);
        foreach (var (box, v) in boxes.Zip(new[] { m.Side, m.Forward, m.Up, m.Turn })) box.Value = Math.Clamp((decimal)v, box.Minimum, box.Maximum);
        filling = false;
    }

    void Moved()
    {
        if (filling || who.SelectedItem == null) return;
        stage.Moves[Who] = new((float)boxes[0].Value, (float)boxes[1].Value, (float)boxes[2].Value, (float)boxes[3].Value);
        changed = true;
    }

    void Save()
    {
        if (stage.Scene == null) return;
        // The installed copy too: the mod reads it again at the next scene start.
        file.Save(stage.Scene.Name, stage.Moves, Directory.Exists(Path.GetDirectoryName(InstalledPath)) ? new[] { InstalledPath } : Array.Empty<string>());
        changed = false;
        Fill();
    }

    void Step(int frames) { playing = false; at = Math.Clamp(Math.Floor(at) + frames, 0, time.Maximum); }
    void Cut(int way)
    {
        if (stage.Scene == null) return;
        var cuts = stage.Scene.CameraCuts();
        Step((way > 0 ? cuts.FirstOrDefault(c => c > (int)at, time.Maximum) : cuts.LastOrDefault(c => c < (int)at, 0)) - (int)Math.Floor(at));
    }

    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern short GetAsyncKeyState(Keys key);

    void Tick()
    {
        Application.DoEvents();
        double passed = Math.Min(0.1, clock.Elapsed.TotalSeconds);
        clock.Restart();
        if (IsDisposed || stage.Scene == null) return;
        if (playing) at = Math.Min(time.Maximum, at + passed * 30);
        stage.Frame = (int)at;
        if (time.Value != stage.Frame) { filling = true; time.Value = stage.Frame; filling = false; }
        var says = $"Frame {stage.Frame} of {time.Maximum}{(changed ? "   (not saved)" : "")}";
        if (where.Text != says) where.Text = says;
        // Only with the stage's window in front, so typing a number doesn't fly the camera.
        if (free.Checked && stage.IsActive)
        {
            float On(Keys k) => GetAsyncKeyState(k) < 0 ? (float)passed : 0;
            const float speed = 400, turn = 70;
            stage.Fly((On(Keys.W) - On(Keys.S)) * speed, (On(Keys.D) - On(Keys.A)) * speed, (On(Keys.E) - On(Keys.Q)) * speed,
                (On(Keys.Right) - On(Keys.Left)) * turn, (On(Keys.Up) - On(Keys.Down)) * turn);
        }
    }
}
