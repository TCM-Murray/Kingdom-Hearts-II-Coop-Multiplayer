using System.Diagnostics;
using System.Numerics;
using System.Windows.Forms;
using OpenKh.Kh2;

namespace SceneEditor;

// The panel beside the stage: pick a scene, drag the timeline, move a character, save.
class Editor : Form
{
    static readonly string CheckedPath = Path.Combine(Program.Home, "checked.txt");
    static readonly Dictionary<string, string> Known = new()
    {
        ["roxas"] = "Roxas", ["sora"] = "Sora", ["P_EX020"] = "Donald", ["P_EX030"] = "Goofy",
        ["H_ZZ020"] = "Donald, close-up", ["H_ZZ030"] = "Goofy, close-up",
    };

    readonly Stage stage;
    readonly List<Scene> scenes;
    readonly MovesFile file = new(Program.Moves);
    readonly HashSet<string> looked = Looked();
    readonly ComboBox filter = new() { DropDownStyle = ComboBoxStyle.DropDownList, Dock = DockStyle.Top };
    readonly TextBox search = new() { PlaceholderText = "Search: tt_event_802, P_EX030...", Dock = DockStyle.Top };
    readonly ListBox list = new() { Dock = DockStyle.Fill, IntegralHeight = false, FormattingEnabled = true };
    readonly TrackBar time = new() { Dock = DockStyle.Top, TickStyle = TickStyle.None, LargeChange = 30 };
    readonly CheckBox byWorld = new() { Text = "By world", Dock = DockStyle.Top, Height = 22 };
    readonly Label where = new() { Dock = DockStyle.Top, Height = 54, Text = "Pick a cutscene in the list above. It shows in the other window." };
    readonly ComboBox who = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 230 };
    const string Unlocked = "\uE785", Shut = "\uE72E";  // the icon font's open and shut padlock
    readonly CheckBox locked = new() { Appearance = Appearance.Button, Text = Unlocked, Font = new("Segoe MDL2 Assets", 10), Size = new(28, 26),
        TextAlign = ContentAlignment.MiddleCenter, AccessibleName = "Lock the selected character" };
    readonly NumericUpDown[] boxes = Enumerable.Range(0, 4).Select(i => new NumericUpDown
        { Minimum = i == 3 ? -360 : -5000, Maximum = i == 3 ? 360 : 5000, Increment = 5, Width = 80 }).ToArray();
    readonly CheckBox free = new() { Text = "Free camera (W A S D, Q E, arrows)", AutoSize = true };
    readonly CheckBox fine = new() { Text = "This scene looks right", AutoSize = true };
    readonly Label note = new() { AutoSize = true, MaximumSize = new(420, 0) };
    readonly Stopwatch clock = Stopwatch.StartNew();
    readonly CheckBox before = new() { Text = "Show without changes (B)", AutoSize = true };
    readonly Dictionary<string, Overlaps.Row> scanned = Overlaps.Read();
    bool playing, filling, changed;
    int rate = 1;  // of Play: 1, 2 or 4
    double at;
    readonly CheckBox mirror = new() { Text = "Mirrored", AutoSize = true };
    readonly CheckBox hide = new() { Text = "Hide", AutoSize = true };
    readonly CheckBox only = new() { Text = "Only this shot", AutoSize = true, Checked = true };
    bool byShot = true;  // as you left "Only this shot", kept from shot to shot
    readonly ComboBox closeUps = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 130 };
    SceneLines moves = new();
    int[] cuts = Array.Empty<int>();
    (int From, int To) shot;
    readonly Dictionary<string, ((int, int) Shot, Placing Before)> moved = new();  // the last shot a whole-scene move was made in, and the line until then
    int place;  // in the list, of the scene that saving took off it
    readonly Stack<(string Who, SceneLines Moves)> undo = new();
    Picks picks;
    (int Id, int Frame) picksOn;  // the Sora actor and the frame its window was opened at
    double stopAt = -1;  // where showing an animation ends
    double lastEdit = -1, now;  // seconds; edits close together are one undo step
    Checker checker;
    List<Checker.Overlap> overlaps = new();
    double checkAt = -1;  // when to look for overlaps again, once the numbers rest

    public static int Run(string[] args)
    {
        if (args.FirstOrDefault() == "--check") return Check();
        var work = Path.Combine(Path.GetTempPath(), "scene_editor");  // OpenKH writes its config and log where it runs
        Directory.CreateDirectory(work);
        var output = args.Length > 3 ? Path.GetFullPath(args[3]) : "";
        Environment.CurrentDirectory = work;
        OpenKh.Game.Config.DebugMode = false;
        OpenKh.Game.Config.ResolutionBoost = 2;

        var scenes = Scenes();
        Console.WriteLine($"{scenes.Count} scenes with Sora, {scenes.Count(CloseUp)} with a close-up of Sora");
        if (args.FirstOrDefault() == "--survey")
        {
            Console.WriteLine($"of {scenes.Count}: Sora on a path {scenes.Count(s => s.PathsOfSora().Any())}, turning {scenes.Count(s => s.Turns() > 0)}, " +
                $"a move over a cut {scenes.Count(s => s.MovesOverCuts() > 0)}; path types {string.Join(", ", scenes.SelectMany(s => s.PathsOfSora()).GroupBy(p => p.Split(' ')[^1]).Select(g => $"{g.Key}: {g.Count()}"))}");
            foreach (var s in scenes.Where(s => s.ClosesWithoutPlace())) Console.WriteLine($"  {s.Name}: a close-up of Sora with no place of its own");
            return 0;
        }
        using var stage = new Stage() { OffScreen = args.Length > 0 };
        if (args.FirstOrDefault() == "--speed")
        {
            var (from, times, gaps, shown, clock, last) = (int.Parse(args[2]), int.Parse(args.ElementAtOrDefault(3) ?? "1"), new List<double>(), new HashSet<int>(), new System.Diagnostics.Stopwatch(), 0.0);
            int rest = 0;
            stage.BeforeFrame = () =>
            {
                if (stage.Scene == null) { stage.Load(scenes.First(s => s.Name == args[1])); stage.Frame = from; return; }
                if (!clock.IsRunning && ++rest < 60) return;  // as someone who looks first, then presses Play
                double now = clock.Elapsed.TotalSeconds;
                if (clock.IsRunning) gaps.Add((now - last) * 1000);
                clock.Start();
                (last, stage.Playing) = (now, true);
                shown.Add(stage.Frame = Math.Min(stage.Scene.End - 1, from + (int)(now * 30 * times)));
                if (now < 10) return;
                Console.WriteLine($"{args[1]}: {shown.Count / now:0.0} of {30 * times} scene frames a second shown, {gaps.Count / now:0} pictures a second, " +
                    $"{gaps.Count(g => g > 50)} waits over 50 ms, the longest {gaps.Max():0} ms");
                stage.Exit();
            };
            stage.Run();
            return 0;
        }
        if (args.FirstOrDefault() == "--shot")
        {
            var frames = new Queue<int>(args[2].Split(',').Select(int.Parse));
            var moves = new MovesFile(Program.Moves);
            stage.BeforeFrame = () =>
            {
                if (stage.Scene == null) { stage.Load(scenes.First(s => s.Name == args[1])); stage.Moves = moves.Of(args[1]); }
                if (frames.Count == 0) stage.Exit(); else stage.Frame = frames.Peek();
            };
            stage.Drawn = s =>
            {
                if (frames.Count == 0) return;
                s.SavePicture($"{output}_{frames.Dequeue()}.png");
                Console.WriteLine($"frame {s.Frame}: {s.Where("roxas")}; {s.Where("P_EX030")}; {s.Where("P_EX020")}; {s.CheckMouse()}");
            };
            stage.Run();
            return 0;
        }
        if (args.FirstOrDefault() == "--scan") return Scan(stage, scenes, args[1]);
        if (args.FirstOrDefault() == "--anims") return Picks.Make(stage, scenes.First(s => s.Name == "tt_event_802"), args.ElementAtOrDefault(1));
        if (args.FirstOrDefault() == "--pictures")
        {
            var (saved, seen, scan) = (new MovesFile(Program.Moves), Looked(), SceneEditor.Overlaps.Read());
            return Page.Make(stage, Some(scenes, args[1]), s => saved.Of(s.Name), (kind, s) => ToDecide(kind, s, saved, seen, scan));
        }
        Application.EnableVisualStyles();
        using var form = new Editor(stage, scenes);
        form.Show();
        stage.BeforeFrame = form.Tick;
        stage.Run();
        return 0;
    }

    static List<Scene> Scenes()
    {
        using var rows = File.OpenRead(Path.Combine(Program.Folders.Data, "00objentry.bin"));
        return Scene.All(Path.Combine(Program.Folders.Data, "ard", "us"), Objentry.Read(rows).ToDictionary(o => (int)o.ObjectId, o => o.ModelName));
    }
    static List<Scene> Some(List<Scene> scenes, string what) => what.Split('/') is [var k, var n]  // a part, or names
        ? scenes.Where((_, i) => i % int.Parse(n) == int.Parse(k)).ToList() : scenes.Where(s => what.Split(',').Contains(s.Name)).ToList();

    static HashSet<string> Looked() => new(File.Exists(CheckedPath) ? File.ReadAllLines(CheckedPath) : Array.Empty<string>());
    const string BothLookRight = " closeups";  // after a scene's name in checked.txt: its close-ups stay as they are
    static bool ToDecide(string kind, Scene s, MovesFile file, HashSet<string> looked, Dictionary<string, Overlaps.Row> scanned) => kind == "spots"
        ? scanned.ContainsKey(s.Name) && !file.Of(s.Name).Moved && !looked.Contains(s.Name)
        : CloseUp(s) && file.Of(s.Name).CloseUps == "" && !looked.Contains(s.Name + BothLookRight);

    // --scan: with everyone at the automatic spots, prints overlaps.txt's lines.
    static int Scan(Stage stage, List<Scene> scenes, string what)
    {
        var part = what.Split('/');
        var some = Some(scenes, what);
        int next = 0;
        stage.BeforeFrame = () =>
        {
            if (next == some.Count) { stage.Exit(); return; }
            var s = some[next++];
            try
            {
                var c = stage.Check(s);
                var found = c.Overlaps(new());
                if (part.Length < 2) Console.WriteLine($"# {s.Name}: Sora's paths: {string.Join(", ", s.PathsOfSora())}; turns: {s.Turns()}; " +
                    string.Join(", ", found.GroupBy(o => o.Who).Select(g => $"{g.Key} {g.Count() * c.Step:0.0} s, up to {g.Max(o => o.Share):0.00}")));
                if (found.Count == 0) return;
                var worst = found.MaxBy(o => o.Share);
                Console.WriteLine(string.Create(System.Globalization.CultureInfo.InvariantCulture,
                    $"{s.Name} {found.Count * c.Step:0.0} {worst.Frame} {worst.Who}"));
            }
            catch (Exception e) { Console.WriteLine($"# not checked: {s.Name}: {e.Message}"); }
        };
        stage.Run();
        return 0;
    }

    // Where the bench saw the DLL put Roxas and Goofy (cutscene_moves, 2026-12-22), and the file kept as it was.
    // The downloaded version's: OpenKH's folders as its settings give them, and one cutscene_moves.txt for editor and mod.
    static void CheckSetup()
    {
        var at = Directory.CreateTempSubdirectory("editor").FullName;
        string In(params string[] parts) => Path.Combine(parts.Prepend(at).ToArray());
        try
        {
            void Is(bool so, string what) { if (!so) throw new Exception("setup: " + what); }
            Is(new Folders(at) is var plain && plain.Data == In("data", "kh2") && plain.Mod == In("mod", "kh2") && plain.Mods == In("mods", "kh2"), "OpenKH's own folders");
            File.WriteAllText(In("mods-manager.yml"), "extractedGameDataPath: E:\\my files: kh\r\ninstalledModsPath: 'F:\\m'\r\ncompiledModPath: \r\nregionId: 0\r\n");
            Is(new Folders(at) is var moved && moved.Data == @"E:\my files: kh\kh2" && moved.Mod == In("mod", "kh2") && moved.Mods == @"F:\m\kh2", "folders put elsewhere");
            File.Delete(In("mods-manager.yml"));
            Is(new Folders(at).ModMoves().Length == 0, "no mod");
            foreach (var d in new[] { In("mods", "kh2", "someone", "coop"), In("mod", "kh2", "dll"), In("own") }) Directory.CreateDirectory(d);
            var (own, start, mod, built) = (In("own", "cutscene_moves.txt"), In("own", "start.txt"), In("mods", "kh2", "someone", "coop", "cutscene_moves.txt"), In("mod", "kh2", "dll", "cutscene_moves.txt"));
            File.WriteAllText(start, "start\n");
            void Take(bool? mods) => Setup.TakeMoves(own, new Folders(at).ModMoves(), start, () => mods ?? throw new Exception("setup: it asks without a reason"));
            bool All(string text) => new[] { own, mod, built }.All(f => !File.Exists(f) || File.ReadAllText(f).Trim() == text);
            int Others() => Directory.GetFiles(In("own")).Length - 2;
            Take(null);
            Is(All("start") && File.Exists(own), "a first start without the mod's file");
            File.Delete(own);
            File.WriteAllText(mod, "mod 1\r\n");
            Take(null);
            Is(All("mod 1") && Others() == 0, "a first start with the mod's file");
            Take(null);
            File.WriteAllText(mod, "mod 2\n");
            Take(true);
            Is(All("mod 2") && Others() == 1 && Directory.GetFiles(In("own"), "*_mine_*").Any(f => File.ReadAllText(f).Trim() == "mod 1"), "the mod's file taken, the editor's kept");
            File.WriteAllText(mod, "mod 3\n");
            Take(false);
            Is(All("mod 2") && Others() == 2 && Directory.GetFiles(In("own"), "*_mod_*").Any(f => File.ReadAllText(f).Trim() == "mod 3"), "the editor's file taken, the mod's kept");
        }
        finally { Directory.Delete(at, true); }
    }

    static int Check()
    {
        void Same(Vector3 got, float x, float y, float z)
        {
            if (Vector3.Distance(got, new(x, y, z)) > 1.5f) throw new Exception($"{got} instead of ({x}, {y}, {z})");
        }
        Same(Placing.Automatic.Place(new(-39, 0, -69), 0).At, 51, 0, -69);
        Same(new Placing(-80, 60, 40, 45).Place(new(-39, 0, -69), 0).At, -119, -40, -9);
        Same(new Placing(0, 100, 0, 0).Place(new(74, 0, -86), -10).At, 57, 0, 12);
        // Pulled along the ground, it ends under the cursor.
        var pulled = new Placing(-80, 60, 40, 45).Pull(new(30, -50), 25);
        var (was, got) = (new Placing(-80, 60, 40, 45).Place(default, 25).At, pulled.Place(default, 25).At);
        Same(got, was.X + 30, was.Y, was.Z - 50);
        // A quarter turn after the place was given: the spot stays, the facing goes on.
        var turned = Placing.Automatic.Place(new Spot { At = new(-39, 0, -69), Along = 0, Facing = 90 });
        Same(turned.At, 51, 0, -69);
        if (turned.Facing != 90) throw new Exception($"facing {turned.Facing}");
        // eh_event_116: a place command in the middle of a turn doesn't stop it (F1539); the numbers are the game's.
        var turns = Scene.Of(new OpenKh.Kh2.Ard.Event.SeqPlayAnimation { FrameEnd = 400, Path = "a" }, new OpenKh.Kh2.Ard.Event.SeqActorPosition { RotationY = 80.6f },
            new OpenKh.Kh2.Ard.Event.Turn { StartFrame = 80, Type = 1, Frame = 31, End = 280 }, new OpenKh.Kh2.Ard.Event.SeqActorPosition { Frame = 100, RotationY = 80.6f });
        foreach (var (at, facing) in new[] { (79, 80.6f), (90, 16.5f), (99, -35.9f), (100, -41.7f), (110, -100), (120, -100) })
            if (Math.Abs(turns.At(0, at).Facing - facing) > 0.2f) throw new Exception($"turned to {turns.At(0, at).Facing} at {at}, not {facing}");
        var path = Path.GetTempFileName();
        File.WriteAllText(path, "# note\na roxas 1 2 3 4\nb sora 5 6 7 8\n");
        var f = new MovesFile(path);
        f.Save("a", new SceneLines { Whole = { ["P_EX030"] = new(0, 1.5f, 0, -10) } });
        f.Save("c", new SceneLines { Whole = { ["roxas"] = new(90, 0, 0, 0) }, Shots = { new("roxas", 30, 60, new(-70, 0, 0, 0, true)) }, CloseUps = "sora" });
        f.Save("e", new SceneLines { Plays = { new(false, 503, 560, "anm_ex/EEX00001C", new(1.5f, -2, 0, 90), new(0, 3, 0, 0)), new(true, 10, 60, "anm_al/EAL10403E", Placing.None, Placing.None) } });
        f.Save("d", new SceneLines { Whole = { ["sora"] = Placing.Hidden }, Shots = { new("roxas", 5, 9, Placing.Hidden) } });
        var back = new MovesFile(path).Of("c");
        if (back.Of("roxas", 29).Side != 90 || back.Of("roxas", 30).Side != -70 || back.Of("roxas", 60).Side != 90 || !back.Of("roxas", 30).Mirror || back.Of("roxas", 29).Mirror || back.CloseUps != "sora")
            throw new Exception("the shot's line isn't read back");
        var gone = new MovesFile(path).Of("d");
        if (gone.Shown("sora", 0) != null || gone.OfSora(false, "P_EX100", 0) != null || gone.OfSora(true, "P_EX100", 4) == null || gone.OfSora(true, "P_EX100", 5) != null || gone.OfSora(true, "P_EX100", 9) == null)
            throw new Exception("a hidden character shows, or one that isn't doesn't");
        // A choice on a page changes its own part of the scene's lines only, and choosing the first way takes it back.
        var had = MovesFile.Of(new[] { "e P_EX030 1 2 3 4", "e P_EX030 hide 5 9", "e closeup sora" });
        var spots = Page.Choose("spots", had, new("", "", new[] { "e roxas -90 0 0 0 5 9" }));
        var closeUp = Page.Choose("closeups", spots, new("", "", new[] { "e closeup roxas" }));
        if (string.Join("|", closeUp.Lines("e")) != "e P_EX030 1 2 3 4|e P_EX030 hide 5 9|e roxas -90 0 0 0 5 9|e closeup roxas"
            || !Page.Choose("spots", spots, new("", "", had.Lines("e").ToArray())).Lines("e").SequenceEqual(had.Lines("e")))
            throw new Exception("a page's choice: " + string.Join("|", closeUp.Lines("e")));
        // Lines for an animation that can't be used, and one that is in another's frames.
        if (new[] { "body 60 50 anm_ex/A", "head 1 5 anm_ex/A", "body 1 5 ex/A", "body 1 5 anm_ex", "body 1 5 anm_ex/A/B", "body 1 5 anm_ex/A 1 2 3", "body 1 5 anm_ex/A 1 2 3 4 9999", "body 1 40000 anm_ex/A", "body 1 5 anm_ex/A mirror" }
            .Any(l => MovesFile.Of(new[] { "x roxas play " + l }).Any) || MovesFile.Of(new[] { "x roxas play body 1 9 anm_ex/A", "x roxas play body 8 12 anm_ex/A", "x roxas play closeup 8 12 anm_ex/A" }).Plays.Count != 2)
            throw new Exception("a bad line for an animation is used");
        Animations();
        // Your names for animations: kept, searched for by nobody but the list, and gone again when emptied.
        var list = Path.Combine(Path.GetTempPath(), "scene_editor_names.txt");
        File.WriteAllText(list, "# a line of text\nP_EX100 anm_ex/EEX00012C  looks around \nbroken\n\n");
        Clip look = Clip.Find("P_EX100", "anm_ex/EEX00012C"), stand = Clip.Find("P_EX100", "anm_ex/EEX00001C");
        var named = new Names(list);
        if (named.Of(look) != "looks around" || named.Of(stand) != "") throw new Exception("the names aren't read");
        named.Give(stand, "  espera,  días \n");
        named.Give(look, " ");
        if (new Names(list) is var again && (again.Of(stand) != "espera, días" || again.Of(look) != "")) throw new Exception("the names aren't kept");
        File.Delete(list);
        // Ticked after the move, "Only this shot" takes it out of the others.
        var late = new SceneLines { Whole = { ["roxas"] = new(70, 0, 0, 0), ["sora"] = new(5, 0, 0, 0) } };
        late.OnlyIn("roxas", 30, 60, new(80, 0, 0, 0));
        late.OnlyIn("sora", 30, 60, null);
        if (late.Of("roxas", 29).Side != 80 || late.Of("roxas", 30).Side != 70 || late.Of("sora", 30).Side != 5 || late.Of("sora", 60) != Placing.None)
            throw new Exception("a move made only for a shot stays in the others");
        // The motion's clock: played once and held, back to its return frame, a wait while it blends in, the command's own loop.
        var play = new OpenKh.Kh2.Ard.Event.SeqPlayAnimation { FrameStart = 100, MotionStartFrame = 5, LoopStart = -1, LoopEnd = -1, BlendFrame = 10 };
        var loop = new OpenKh.Kh2.Ard.Event.SeqPlayAnimation { FrameStart = 100, LoopStart = 40, LoopEnd = 130 };
        var mixed = new OpenKh.Kh2.Ard.Event.SeqPlayAnimation { FrameStart = 100, LoopStart = 26, LoopEnd = 75, BlendFrame = 5 };  // as eh_event_116 played it in the game
        if (Poser.Wrap(90, 60, 60) != 60 || Poser.Wrap(60, 60, 0) != 0 || Poser.Wrap(110, 100, 40) != 50 || Poser.Wrap(59, 60, 0) != 59
            || Scene.Clock(play, 104, true) != (5, 0.5f) || Scene.Clock(play, 110, true) != (6, 1) || Scene.Clock(play, 104, false) != (9, 1) || Scene.Clock(loop, 240, false) != (50, 1)
            || Scene.Clock(loop, 230, false) != (130, 1) || Scene.Clock(loop, 231, false) != (41, 1) || Scene.Clock(loop, 320, false) != (130, 1)
            || Scene.Clock(mixed, 180, true) != (76, 1) || Scene.Clock(mixed, 181, true) != (27, 1))
            throw new Exception("the motion's clock");
        // The view angle of he_event_105's shot at frame 37, whose first key comes 13 frames in: it holds until then.
        var angle = new List<OpenKh.Kh2.Ard.Event.CameraKeys> { new() { Interpolation = OpenKh.Kh2.Motion.Interpolation.Hermite, KeyFrame = 221, Value = 37.942f }, new() { Interpolation = OpenKh.Kh2.Motion.Interpolation.Hermite, KeyFrame = 256, Value = 36.356f } };
        if (Scene.Value(angle, 0) != 37.942f || Scene.Value(angle, 12) != 37.942f || Scene.Value(angle, 14) is not (< 37.942f and > 36.356f)) throw new Exception("the camera before its first key");
        Matrix4x4[] Pose(string anb, string mdlx, double frame)
        {
            var data = Program.Folders.Data;
            using var a = File.OpenRead(new[] { "us", "fm" }.Select(l => Path.Combine(data, "anm", l, anb + ".anb")).First(File.Exists));
            using var m = File.OpenRead(Path.Combine(data, "obj", mdlx + ".mdlx"));
            return new Ps2Motion(a, m).At(frame);
        }
        // Where bones were in the running game (bb_event_114): an elbow with a point to turn to, a motion that starts at frame
        // 106 of its file, a lip in the English lip sync.
        foreach (var (anb, mdlx, frame, bone, at) in new (string, string, int, int, Vector3)[] {
            ("bb/n_ex850/EBB11405E", "N_EX850", 167, 105, new(18.54f, 178.73f, -208.12f)),
            ("bb/h_bb010/EBB11406E", "H_BB010_TSURU", 19, 0, new(20.04f, 113.83f, 265.08f)),
            ("bb/h_bb010/EBB11401E", "H_BB010_TSURU", 30, 132, new(-6.79f, 154.37f, 89.67f)) })
            if (Vector3.Distance(Pose(anb, mdlx, frame)[bone].Translation, at) > 0.2f) throw new Exception($"{anb} isn't as in the game");
        // The other pieces of the PS2 code that OpenKH lacks: solved, bones of a sane size and place.
        foreach (var (anb, mdlx) in new[] { ("lm/n_lm050/ELM90318E", "N_LM050_RTN"), ("lk/b_lk120/ELK21301E", "B_LK120"), ("he/n_he010/EHE13908E", "N_HE010_RTN"), ("eh/n_ex820/EEH10395A", "N_EX820") })
            if (Pose(anb, mdlx, 10).Any(b => !(b.Translation.Length() < 10000) || !(Math.Abs(b.GetDeterminant()) < 10))) throw new Exception($"{anb} isn't solved");
        // A flip leaves the body's middle where it was, and flipping twice gives the line back.
        var spot = new Spot { At = new(10, 0, 20), Facing = -125, Along = 30 };
        var (line, middle) = (new Placing(80, 40, 0, 15), new Vector3(60, 0, -25));
        var flipped = line.Flip(middle, spot);
        Vector2 Middle(Placing p, Vector3 c)
        {
            var (at, facing) = p.Place(spot);
            var w = Vector3.Transform(c, Matrix4x4.CreateRotationY((180 - facing) * MathF.PI / 180));  // as Stage.Pose
            return new(at.X + w.X, at.Z - w.Z);
        }
        if (Vector2.Distance(Middle(line, middle), Middle(flipped, middle with { X = -60 })) > 1.5f || !flipped.Mirror || flipped.Flip(middle with { X = -60 }, spot) != line)
            throw new Exception($"the flip moves the body: {flipped}");
        var text = File.ReadAllText(path);
        File.Delete(path);
        if (text != "# note\na P_EX030 0 1.5 0 -10\nb sora 5 6 7 8\nc roxas 90 0 0 0\nc roxas -70 0 0 0 30 60 mirror\nc closeup sora\ne roxas play body 503 560 anm_ex/EEX00001C 1.5 -2 90 0 3\ne roxas play closeup 10 60 anm_al/EAL10403E 0 0 0 0 0\nd sora hide\nd roxas hide 5 9\n") throw new Exception(text);
        CheckSetup();
        Console.WriteLine("check: OK");
        return 0;
    }

    // Roxas's own animations: which lines one gives, and his body where it was as it begins and as the loop takes over.
    static void Animations()
    {
        var all = Scenes();
        var s = all.First(s => s.Name == "eh_event_116");
        const int id = 0, from = 430, to = 630;  // the scene's Sora, inside one shot
        // A walk carries its actor: where the game had Roxas in the middle of one, an Aladdin who stays where his ended, and a
        // Sora who has come down a hill, where the game had him and leaning as far as his body did.
        var (aladdin, hill) = (all.First(s => s.Name == "al_event_205"), all.First(s => s.Name == "lk_event_104"));
        foreach (var (scene, who, way, at, x, z) in new[] { (s, id, Placing.Automatic, 336, 200.9f, -1853.2f), (aladdin, 5, Placing.None, 64, -30, 1508), (aladdin, 5, Placing.None, 65, -30, 1508), (aladdin, 5, Placing.None, 100, -30, 1508), (hill, 0, Placing.None, 150, -3330.3f, -2900.3f) })
            if (way.Place(scene.At(who, at)).At is var on && Vector2.Distance(new(on.X, on.Z), new(x, z)) > 1) throw new Exception($"{scene.Name}: a walk brought {who} to {on} at frame {at}, not ({x}, {z})");
        var lion = hill.At(0, 150);
        var (stood, faces) = Placing.None.Place(lion);
        if (lion.Ground?.Tilt(stood, faces) is not (> 0.18f and < 0.21f)) throw new Exception($"on the hill Sora leans {lion.Ground?.Tilt(stood, faces)}");
        if (hill.At(0, 50).Ground != null || hill.At(0, 650).Ground != null) throw new Exception("Sora is on the floor while the scene has it off");
        if (Placing.Automatic.Place(lion).At.Y - stood.Y is > -1 and < 1) throw new Exception("Roxas has Sora's height on the hill, not his own");
        var motions = new Dictionary<string, Ps2Motion>();
        Matrix4x4[] Pose(string path, double frame)
        {
            var c = Clip.Find("P_EX100", path);
            if (!motions.TryGetValue(path, out var m)) motions[path] = m = new(File.OpenRead(c.File), File.OpenRead(Path.Combine(Program.Folders.Data, "obj", "P_EX100.mdlx")));
            return m.At(Poser.Wrap(frame, m.End, m.Return));
        }
        foreach (var (path, over) in new[] { ("anm_eh/EEH12901E", 539), ("anm_dc/EDC10701E", 500), ("anm_ex/EEX09101A", to), ("anm_ex/EEX00018E", to) })  // two that walk and turn, a loop, a long one
        {
            var m = new SceneLines();
            if (!Play.Put(m, false, from, to, Clip.Find("P_EX100", path), Clip.Standing["P_EX100"], s.IsCut(from), (p, others) => p.Settled(others, s, id, spot => Poser.Free(Pose(spot.Motion, spot.MotionFrame), spot.Free))))
                throw new Exception($"{path} isn't put");
            if (m.Plays[0].From != from || m.Plays[0].To != over || m.Plays[^1].To != to || m.Plays.Count != (over < to ? 2 : 1)) throw new Exception($"{path}: {string.Join("; ", m.Plays.Select(p => p.Line))}");
            Vector3 At(int frame)
            {
                var spot = Play.Twin(m, s, id, frame);
                var body = Play.Body(Poser.Free(Pose(spot.Motion, spot.MotionFrame), spot.Free));
                if (spot.Blend < 1) body = Play.Body(Poser.Free(Pose(spot.Before, spot.BeforeFrame), spot.BeforeFree)).Part(spot.Blend, body);
                var (at, facing) = Placing.Automatic.Place(spot);
                return body.Place(at, facing).At;
            }
            foreach (int frame in Enumerable.Range(from, 9).Concat(over < to ? Enumerable.Range(over, 9) : Array.Empty<int>()))
                if (Vector3.Distance(At(frame - 1), At(frame)) > 0.2f) throw new Exception($"{path}: his body moves by {Vector3.Distance(At(frame - 1), At(frame))} at frame {frame}");
            if (Play.Twin(m, s, id, to).Motion != s.At(id, to).Motion) throw new Exception($"{path} goes on after its last frame");
        }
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

        filter.Items.AddRange(new object[] { "Roxas stands in someone, worst first", "Not looked at", "Moved by hand", "Looks right", "Close-ups of Sora", "All with Sora" });
        list.Format += (_, e) => e.Value = Describe((Scene)e.ListItem);
        void Refill() { place = 0; Fill(); }
        filter.SelectedIndexChanged += (_, _) => Refill();
        search.TextChanged += (_, _) => Refill();
        byWorld.CheckedChanged += (_, _) => Refill();
        list.SelectedIndexChanged += (_, _) => { if (!filling && list.SelectedItem is Scene s && s != stage.Scene) Open(s); };
        time.ValueChanged += (_, _) => { if (!filling) { at = time.Value; playing = false; } };
        who.SelectedIndexChanged += (_, _) => ShowScope();
        locked.CheckedChanged += (_, _) => locked.Text = locked.Checked ? Shut : Unlocked;
        new ToolTip().SetToolTip(locked, "Locked: the mouse moves only the character selected here, whoever you click.");
        foreach (var b in boxes) b.ValueChanged += (_, _) => Moved();
        mirror.CheckedChanged += (_, _) => { if (!filling && who.SelectedItem != null) Change(stage.Flip(Who, Now)); };
        // Shown again: as in the rest of the scene, or where the mod puts it.
        hide.CheckedChanged += (_, _) => { if (!filling && who.SelectedItem != null) Change(hide.Checked ? Placing.Hidden : only.Checked && moves.OfScene(Who).Hide ? new SceneLines().OfScene(Who) : null); };
        only.CheckedChanged += (_, _) => ShowMove();
        only.Click += (_, _) => { byShot = only.Checked; OnlyHere(); };
        closeUps.Items.AddRange(new object[] { "Both", "Sora only", "Roxas only" });
        closeUps.SelectedIndexChanged += (_, _) => { if (!filling) Edit(m => m.CloseUps = new[] { "", "sora", "roxas" }[closeUps.SelectedIndex]); };
        free.CheckedChanged += (_, _) => stage.FreeCamera = free.Checked;
        fine.CheckedChanged += (_, _) =>
        {
            if (filling || stage.Scene == null) return;
            if (fine.Checked) looked.Add(stage.Scene.Name); else looked.Remove(stage.Scene.Name);
            KeepLooked();
        };
        FormClosing += (_, e) => { e.Cancel = !MayLeave(); if (!e.Cancel) { Picks.StopMaking(); stage.Exit(); } };

        Controls.Add(list);
        Controls.Add(byWorld);
        Controls.Add(search);
        Controls.Add(filter);
        // Bottom rows stack upwards: the last one added is the lowest.
        var bottom = new Panel { Dock = DockStyle.Bottom, Height = 462 };
        bottom.Controls.Add(Row(note));
        bottom.Controls.Add(Row(Name("Close-ups show"), closeUps));
        bottom.Controls.Add(Row(Name("Character"), locked, who, only));
        bottom.Controls.Add(Row(Name("Side"), boxes[0], Name("Forward"), boxes[1], mirror, hide));
        bottom.Controls.Add(Row(Name("Up"), boxes[2], Name("Turn"), boxes[3], Button("Back to automatic", () => { if (who.SelectedItem != null) Change(only.Checked && moves.Whole.ContainsKey(Who) ? new SceneLines().OfScene(Who) : null); })));
        bottom.Controls.Add(Row(Button("Suggest a spot", Suggest), Button("Undo", Undo), before, Button("Animation...", OpenPicks)));
        bottom.Controls.Add(Row(Button("Suggested spots...", () => OpenPages("spots")), Button("Pick close-ups...", () => OpenPages("closeups"))));
        bottom.Controls.Add(Row(free));
        bottom.Controls.Add(Row(fine, Button("Save", Save), Button("Next scene", NextScene)));
        Button fast = null;
        fast = Button("x1", () => fast.Text = $"x{(rate = rate == 4 ? 1 : rate * 2)}");
        bottom.Controls.Add(Row(Button("Play / pause", () => playing = !playing), fast, Button("<", () => Step(-1)), Button(">", () => Step(1)),
            Button("Shot before", () => Cut(-1)), Button("Next shot", () => Cut(1)), Button("Next overlap", NextOverlap)));
        bottom.Controls.Add(where);
        bottom.Controls.Add(time);
        Controls.Add(bottom);
        filter.SelectedIndex = 0;
    }

    string Who => ((KeyValuePair<string, string>)who.SelectedItem).Key;

    string Describe(Scene s) => (byWorld.Checked ? $"{Constants.WorldNames[s.World]}:  " : "") + $"{s.Name}  ({s.Room})" + (file.Of(s.Name).Any ? "  moved" : looked.Contains(s.Name) ? "  right" : "")
        + (scanned.TryGetValue(s.Name, out var o) ? $"  {o.Seconds:0.#} s in {Known.GetValueOrDefault(o.Who, o.Who)}" : "");

    static bool CloseUp(Scene s) => s.Actors.Values.Any(n => Scene.IsSora(n) && Scene.IsCloseUp(n));

    void Fill()
    {
        filling = true;
        var moved = file.Scenes();
        bool Fits(Scene s) => filter.SelectedIndex switch
        {
            0 => ToDecide("spots", s, file, looked, scanned),
            1 => !moved.Contains(s.Name) && !looked.Contains(s.Name),
            2 => moved.Contains(s.Name),
            3 => looked.Contains(s.Name),
            4 => CloseUp(s),
            _ => true,
        };
        var show = scenes.Where(s => Fits(s) && (search.Text == "" || s.Name.Contains(search.Text, StringComparison.OrdinalIgnoreCase)
            || Constants.WorldNames[s.World].Contains(search.Text, StringComparison.OrdinalIgnoreCase)
            || s.Actors.Values.Any(n => n.Contains(search.Text, StringComparison.OrdinalIgnoreCase))))
            .OrderBy(s => byWorld.Checked ? s.World : 0).ThenByDescending(s => filter.SelectedIndex == 0 ? scanned[s.Name].Seconds : 0)
            .ThenBy(s => byWorld.Checked ? s.Name : "").ToArray();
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
        picks?.Close();
        stopAt = -1;
        UseWaitCursor = true;
        stage.Load(s);
        UseWaitCursor = false;
        moves = file.Of(s.Name);
        cuts = s.CameraCuts().Append(0).Append(s.End).Distinct().Order().ToArray();
        shot = (0, 0);
        closeUps.Enabled = CloseUp(s);
        undo.Clear();
        moved.Clear();
        changed = false;
        checker = stage.Check(s);
        overlaps = checker.Overlaps(moves);
        checkAt = -1;
        filling = true;
        (time.Maximum, time.Value, at, playing) = (Math.Max(1, s.End - 1), 0, 0, false);
        fine.Checked = looked.Contains(s.Name);
        who.DisplayMember = "Value";
        who.Items.Clear();
        foreach (var n in new[] { "roxas", "sora" }.Concat(s.Actors.Values.Where(n => !Scene.IsSora(n) && !Scene.IsKeyblade(n)).Distinct().Order()))
            who.Items.Add(KeyValuePair.Create(n, Known.TryGetValue(n, out var k) ? $"{k} ({n})" : n));
        filling = false;
        who.SelectedIndex = 0;
        Tell();
    }

    void ShowScope()
    {
        if (filling || who.SelectedItem == null) return;
        only.Checked = byShot || moves.Shots.Any(s => s.Has(Who, shot.From));
        ShowMove();
    }

    void ShowMove()
    {
        if (filling || who.SelectedItem == null) return;
        filling = true;
        var m = only.Checked ? moves.Of(Who, shot.From) : moves.OfScene(Who);
        (mirror.Checked, hide.Checked, mirror.Enabled) = (m.Mirror, m.Hide, !m.Hide);
        foreach (var b in boxes) b.Enabled = !m.Hide;
        if (m.Hide) m = Placing.None;
        closeUps.SelectedIndex = moves.CloseUps switch { "sora" => 1, "roxas" => 2, _ => 0 };
        foreach (var (box, v) in boxes.Zip(new[] { m.Side, m.Forward, m.Up, m.Turn })) box.Value = Math.Clamp((decimal)v, box.Minimum, box.Maximum);
        filling = false;
    }

    void Moved()
    {
        if (filling || who.SelectedItem == null) return;
        Change(new((float)boxes[0].Value, (float)boxes[1].Value, (float)boxes[2].Value, (float)boxes[3].Value, Now.Mirror));
    }

    Placing Now => only.Checked ? moves.Of(Who, shot.From) : moves.OfScene(Who);

    // The selected character's numbers, for the scene or this shot only; null: no line of its own.
    void Change(Placing to)
    {
        if (!only.Checked && (!moved.TryGetValue(Who, out var last) || last.Shot != shot)) moved[Who] = (shot, moves.Whole.GetValueOrDefault(Who));
        Edit(m =>
        {
            if (!only.Checked)
            {
                if (to == null) m.Whole.Remove(Who); else m.Whole[Who] = to;
                return;
            }
            m.Shots.RemoveAll(s => s.Has(Who, shot.From));
            if (to != null) m.Shots.Add(new(Who, shot.From, shot.To, to));
        });
    }

    // "Only this shot" ticked after the move: the move goes along, out of the other shots.
    void OnlyHere()
    {
        if (!only.Checked || who.SelectedItem == null || !moved.TryGetValue(Who, out var last) || last.Shot != shot
            || last.Before == moves.Whole.GetValueOrDefault(Who) || moves.Shots.Any(s => s.Has(Who, shot.From))) return;
        lastEdit = -1;  // its own undo step
        Edit(m => m.OnlyIn(Who, shot.From, shot.To, last.Before));
        moved.Remove(Who);
    }

    // Every edit goes through here: undo, the numbers, the check once they rest.
    void Edit(Action<SceneLines> edit)
    {
        if (stage.Scene == null) return;
        if (now - lastEdit > 0.7 || undo.Count == 0 || undo.Peek().Who != Who) undo.Push((Who, moves.Copy()));
        lastEdit = now;
        edit(moves);
        changed = !moves.Lines("").SequenceEqual(file.Of(stage.Scene.Name).Lines(""));
        before.Checked = false;
        checkAt = now + 0.3;
        ShowMove();
    }

    void Undo()
    {
        if (undo.Count == 0) return;
        (var name, moves) = undo.Pop();
        Select(name);
        lastEdit = -1;
        changed = !moves.Lines("").SequenceEqual(file.Of(stage.Scene.Name).Lines(""));
        checkAt = now;
        ShowMove();
        if (picks is { IsDisposed: false }) ShowPicks();
    }

    void Select(string name)
    {
        for (int i = 0; i < who.Items.Count; ++i)
            if (((KeyValuePair<string, string>)who.Items[i]).Key == name) who.SelectedIndex = i;
    }

    void Suggest()
    {
        if (stage.Scene == null) return;
        bool here = only.Checked;
        Select("roxas");
        only.Checked = here;
        UseWaitCursor = true;
        var place = checker.Suggest(moves, only.Checked ? new[] { shot } : null, stage.Blocked);
        UseWaitCursor = false;
        lastEdit = -1;
        Change(place);
    }

    public static string NameOf(string model) => Scene.IsSora(model) ? "Sora" : Known.GetValueOrDefault(model, model);
    void Tell() => note.Text = overlaps.Count == 0 ? "Roxas stands in nobody on camera." :
        $"Roxas stands in someone for {overlaps.Count * checker.Step:0.#} s: " + string.Join(", ", overlaps.GroupBy(o => o.Who)
            .Select(g => $"{NameOf(g.Key)} from frame {g.Min(o => o.Frame)}"));

    void NextOverlap()
    {
        var next = overlaps.FirstOrDefault(o => o.Frame > (int)at) ?? overlaps.FirstOrDefault();
        if (next != null) Step(next.Frame - (int)Math.Floor(at));
    }

    void NextScene()
    {
        int next = list.SelectedIndex >= 0 ? list.SelectedIndex + 1 : place < list.Items.Count ? place : 0;  // saving can take the scene off the list
        if (next < list.Items.Count) list.SelectedIndex = next;
    }

    void Save()
    {
        if (stage.Scene == null) return;
        Store(stage.Scene.Name, moves);
        changed = false;
        if (list.SelectedIndex >= 0) place = list.SelectedIndex;
        Fill();
    }

    // The mod's copies too: the game reads its own again at the next scene start.
    void Store(string scene, SceneLines lines) => file.Save(scene, lines, Program.Folders.ModMoves());
    void KeepLooked() => File.WriteAllLines(CheckedPath, looked.Order());

    void OpenPages(string kind)
    {
        var byName = scenes.ToLookup(s => s.Name);
        var all = Page.All(kind).Where(p => byName.Contains(p.Scene)).ToArray();
        var pages = all.Where(p => ToDecide(kind, byName[p.Scene].First(), file, looked, scanned))
            .OrderByDescending(p => kind == "spots" ? scanned[p.Scene].Seconds : 0).ThenBy(p => p.Title).ToArray();
        if (pages.Length > 0) { new Review(kind, pages, (p, way) => Choose(kind, p, way), p => Adjust(kind, p)).Show(); return; }
        if (all.Length > 0) { MessageBox.Show(this, "All of them are decided.", Text); return; }
        if (MessageBox.Show(this, "The pictures aren't made yet. Make them now? It takes some minutes, in the background; then press this button again.", Text, MessageBoxButtons.YesNo) != DialogResult.Yes) return;
        for (int k = 0; k < 4; ++k) Process.Start(new ProcessStartInfo(Environment.ProcessPath, $"--pictures {k}/4") { CreateNoWindow = true });
    }

    void Choose(string kind, Page page, int way)
    {
        Store(page.Scene, Page.Choose(kind, file.Of(page.Scene), page.Ways[way]));
        var mark = page.Scene + (kind == "spots" ? "" : BothLookRight);
        if (way == 0) looked.Add(mark); else looked.Remove(mark);  // the first way: as it is now
        KeepLooked();
        if (stage.Scene?.Name == page.Scene && !changed)
        {
            moves = file.Of(page.Scene);
            undo.Clear();
            checkAt = now;
            filling = true;
            fine.Checked = looked.Contains(page.Scene);
            filling = false;
            ShowMove();
        }
        Fill();
    }

    void Adjust(string kind, Page page)
    {
        Open(scenes.First(s => s.Name == page.Scene));
        if (stage.Scene.Name != page.Scene) return;
        Step(page.Frames[0]);
        lastEdit = -1;
        if (kind == "spots" && !moves.Moved) Edit(_ => moves = Page.Choose(kind, moves, page.Ways[1]));
        Activate();
    }

    // Roxas's own animation, for the shot he's in: the model of his that the camera shows.
    void OpenPicks()
    {
        if (stage.Scene is not { } s) return;
        (playing, before.Checked, stopAt) = (false, false, -1);
        int id = stage.OnCamera();
        var folder = id < 0 ? "" : s.AnimationFolder(id).ToUpperInvariant();
        if (!Clip.Standing.ContainsKey(folder)) { MessageBox.Show(this, "Roxas isn't in the scene at this frame.", Text); return; }
        picks?.Close();
        picks = new((job, clip, then) => PutPlay(id, job, clip, then), job => Animate(m => Play.Take(m, job.Face, job.From, job.Most)), Show);
        picks.Show(this);
        picksOn = (id, stage.Frame);
        ShowPicks();
    }
    void ShowPicks()
    {
        var (s, (id, frame)) = (stage.Scene, picksOn);
        var folder = s.AnimationFolder(id).ToUpperInvariant();
        bool face = Scene.IsCloseUp(s.NameOf(id));
        var here = moves.Plays.Where(p => p.CloseUp == face).OrderBy(p => p.From).ToList();
        int k = here.FindIndex(p => p.From <= frame && p.To > frame);
        bool Loops(Play p) => Clip.Find(folder, p.Path)?.Loops == true;
        if (k > 0 && Loops(here[k]) && here[k - 1].To == here[k].From && !Loops(here[k - 1])) --k;  // the loop after one: they are one choice
        var has = k < 0 ? Array.Empty<Play>() : !Loops(here[k]) && k + 1 < here.Count && here[k + 1].From == here[k].To && Loops(here[k + 1]) ? new[] { here[k], here[k + 1] } : new[] { here[k] };
        int from = has.Length > 0 ? has[0].From : frame;
        int to = has.Length > 0 ? has[^1].To : Math.Min(cuts.First(c => c > frame), here.Where(p => p.From > frame).Select(p => p.From).DefaultIfEmpty(s.End).Min());
        picks.Work(new(s.Name, s.World, face, folder, from, s.IsCut(from), to, to, s.End), has);
    }

    string PutPlay(int id, Picks.Job job, Clip clip, string then)
    {
        var next = moves.Copy();
        Play.Take(next, job.Face, job.From, job.Most);
        job = job with { To = Math.Min(job.To, stage.Scene.Leaves(id, job.From)) };
        if (!Play.Put(next, job.Face, job.From, job.To, clip, then, job.Cut, (p, others) => stage.Settled(p, others, id))) return "The tool can't play this one.";
        int left = Rooms.Left(job.Scene, next, FolderOf);
        if (left < 0) return $"The game has no memory left for this one in this scene ({clip.Bytes >> 10} KB; {-left} KB too many). Take out another of his animations here first, or pick a shorter one.";
        Animate(m => m.Plays = next.Plays);
        Show(job);
        return null;
    }
    // The model whose animations Roxas's body or close-up plays here; "": the scene has none.
    string FolderOf(bool face) => stage.Scene.Actors.FirstOrDefault(a => Scene.IsSora(a.Value) && Scene.IsCloseUp(a.Value) == face) is { Value: not null } a ? stage.Scene.AnimationFolder(a.Key).ToUpperInvariant() : "";
    void Animate(Action<SceneLines> edit) { lastEdit = -1; Edit(edit); }
    void Show(Picks.Job job) => (at, playing, stopAt) = (Math.Max(cuts.Last(c => c <= job.From), job.From - 15), true, job.To);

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
        if (playing) at = Math.Min(time.Maximum, at + passed * 30 * rate);
        if (!playing) stopAt = -1;
        else if (stopAt >= 0 && at >= stopAt) (at, playing, stopAt) = (stopAt - 1, false, -1);
        stage.Frame = (int)at;
        if (time.Value != stage.Frame) { filling = true; time.Value = stage.Frame; filling = false; }
        var says = $"Frame {stage.Frame} of {time.Maximum}, shot {shot.From} to {shot.To}{(changed ? "   (not saved)" : "")}"
            + (stage.Stiff.IsEmpty ? "" : $"\nStiff only here, the tool can't play it: {string.Join(", ", stage.Stiff.Keys.Order().Select(n => Known.GetValueOrDefault(n, n)))}");
        if (moves.Plays.Where(p => p.From <= stage.Frame && p.To > stage.Frame).Select(p => Clip.Find(FolderOf(p.CloseUp), p.Path) is { } c ? Picks.Called(c) : p.Name).ToArray() is { Length: > 0 } own) says += $"\nRoxas in his own animation: {string.Join(", ", own)}";
        if (where.Text != says) where.Text = says;
        if (stage.Frame < shot.From || stage.Frame >= shot.To)  // another shot: its own line, if it has one
        {
            shot = (cuts.Last(c => c <= stage.Frame), cuts.FirstOrDefault(c => c > stage.Frame, stage.Scene.End));
            ShowScope();
        }
        stage.Moves = before.Checked ? new() : moves;
        stage.Playing = playing;
        stage.Marked = playing ? "" : Who;
        now += passed;
        if (checkAt >= 0 && now >= checkAt)
        {
            overlaps = checker.Overlaps(moves);
            checkAt = -1;
            Tell();
        }
        Shortcuts();
        if (stage.IsActive) Drag();
        // Only with the stage's window in front, so typing a number doesn't fly the camera.
        if (free.Checked && stage.IsActive)
        {
            float On(Keys k) => GetAsyncKeyState(k) < 0 ? (float)passed : 0;
            const float speed = 400, turn = 70;
            stage.Fly((On(Keys.W) - On(Keys.S)) * speed, (On(Keys.D) - On(Keys.A)) * speed, (On(Keys.E) - On(Keys.Q)) * speed,
                (On(Keys.Right) - On(Keys.Left)) * turn, (On(Keys.Up) - On(Keys.Down)) * turn);
        }
    }

    readonly HashSet<Keys> down = new();
    bool Pressed(Keys k)
    {
        if (GetAsyncKeyState(k) >= 0) { down.Remove(k); return false; }
        return down.Add(k);
    }

    // In either window; the plain keys not while a panel control uses them.
    void Shortcuts()
    {
        bool mine = ActiveForm == this, ctrl = GetAsyncKeyState(Keys.ControlKey) < 0;
        var keys = new[] { Keys.Space, Keys.Oemcomma, Keys.OemPeriod, Keys.PageUp, Keys.PageDown, Keys.N, Keys.B, Keys.Z, Keys.S, Keys.F6 }.Where(Pressed).ToArray();
        if (!stage.IsActive && !mine) return;
        bool plain = !ctrl && (stage.IsActive || ActiveControl is not (TextBox or NumericUpDown or ButtonBase or ListControl));
        foreach (var k in keys)
            switch (k)
            {
                case Keys.Space when plain: playing = !playing; break;
                case Keys.Oemcomma when plain: Step(-1); break;
                case Keys.OemPeriod when plain: Step(1); break;
                case Keys.PageUp when plain: Cut(-1); break;
                case Keys.PageDown when plain: Cut(1); break;
                case Keys.N when plain: NextOverlap(); break;
                case Keys.B when plain: before.Checked = !before.Checked; break;
                case Keys.Z when ctrl: Undo(); break;
                case Keys.S when ctrl: Save(); break;
                case Keys.F6: NextScene(); break;
            }
    }

    // Left button: pick a character and pull it along the ground; right button: turn the selected one.
    bool left, right;
    Placing start;
    Vector2 from;
    float fromX;
    void Drag()
    {
        var m = Microsoft.Xna.Framework.Input.Mouse.GetState(stage.Window);
        var size = stage.GraphicsDevice.Viewport;
        bool inside = m.X >= 0 && m.Y >= 0 && m.X < size.Width && m.Y < size.Height;
        bool l = m.LeftButton == Microsoft.Xna.Framework.Input.ButtonState.Pressed, r = m.RightButton == Microsoft.Xna.Framework.Input.ButtonState.Pressed;
        if ((l && !left || r && !right) && inside)
        {
            playing = false;
            if (l && !locked.Checked && stage.Pick(m.X, m.Y) is { Length: > 0 } name) Select(name);
            start = Now.Hide ? null : Now;
            (from, fromX) = (stage.Ground(Who, m.X, m.Y)?.At ?? new(float.NaN), m.X);
            lastEdit = -1;  // its own undo step
        }
        else if (l && left && start != null && stage.Ground(Who, m.X, m.Y) is { } g && !float.IsNaN(from.X) && (g.At - from).Length() > 2)
        {
            var to = start.Pull(g.At - from, g.Along);
            if (to != Now) Change(to);
        }
        else if (r && right && start != null && Math.Abs(m.X - fromX) > 3)
        {
            var to = start with { Turn = MathF.Round((start.Turn + (m.X - fromX) / 2) % 360) };
            if (to != Now) Change(to);
        }
        if (!l && !r) start = null;
        (left, right) = (l, r);
    }
}
