// The files that hold something of the game, made on each PC from the player's own extracted copy, since the download has
// none: Sora's and the Keyblade's motion sets (Msets.cs), the pictures (Labels.cs) and Roxas (Program.cs).
//   prepare <mod\kh2> [pipe]   the game's start runs it (src/dll/game_files.cpp); without a pipe: a console's run (tools/deploy.py)
// It has no window. It tells the game, a line each through that pipe, and the game's own INFORMATION box shows it:
//   early               the few things the game reads before that box are in place: the game may go on
//   <percent> <step>    how far it is, and what it makes
//   ! <why>             it can't; | = a new line, four of at most 52 letters fit
// What it makes stays in <mod>\kh2coop_files, beside the folder a Mods Manager Build empties, and goes from there to every
// name the game asks for, as hard links: Roxas's files repeat a lot, and a new Build needs no new making. ready.txt, written
// last, lists the files in place with their sizes: the DLL reads it at each start and calls this only when one is missing.
// Exit code: 0 all in place, 1 it couldn't, 2 the game was closed.
using System.IO.Pipes;
using System.Runtime.InteropServices;
using System.Text.Json;
using OpenKh.Kh2;
using YamlDotNet.Serialization;

class Prepare
{
    record Item(string File, long Size, long Time, List<string> Names);  // a file of the store and its names under mod\kh2
    record Made(string Tool, Dictionary<string, string> Inputs, List<Item> Items);

    // The game's files that tell a new extraction; the pictures' own sources are added as Labels.cs asks for them.
    static readonly string[] GameFiles = ["00objentry.bin", "obj/P_EX100.mset", "obj/P_EX200.mset", "remastered/obj/P_EX110.mdlx/-0.dds"];
    static readonly string[] MotionSets = ["P_EX100.mset", "W_EX010.mset"];
    const string Table = "00objentry.bin";

    const int LogLines = 530;  // about what a run logs after Early: the percentage follows the log's lines

    readonly string mod, home;
    readonly TextWriter? game;  // null: a console's run
    readonly Mutex one = new(false, "kh2coop_prepare");  // two games started at once: the second waits for the first's files
    Labels? labels;
    Task? pictures;
    readonly bool done;
    bool told, early;
    string step = "";
    int lines, percent;
    HashSet<string> standIns = [];
    public int Code { get; private set; }
    public string Data { get; private set; } = "";
    public string RoxasOut => Path.Combine(Work, "roxas");
    string Work => Path.Combine(home, "work");
    string Store => Path.Combine(home, "store");
    string MadeList => Path.Combine(home, "made.json");
    string Rows => Path.Combine(home, "rows.bin");
    string Ready => Path.Combine(mod, "coop_prepare", "ready.txt");
    string LogPath => Path.Combine(home, "prepare.log");

    // Null when this is a developer's run of make_roxas alone.
    public static Prepare? From(string[] args) => args.Length > 1 && args[0] == "prepare" ? new Prepare(args[1], args.ElementAtOrDefault(2)) : null;

    Prepare(string folder, string? pipe)
    {
        var screen = Console.Out;
        // Not the standard output: .NET says nothing when that one's reader is gone.
        if (pipe != null) game = TextWriter.Synchronized(new StreamWriter(new AnonymousPipeClientStream(PipeDirection.Out, pipe)) { AutoFlush = true, NewLine = "\n" });
        mod = Path.GetFullPath(folder);
        home = Path.Combine(Path.GetDirectoryName(mod)!, "kh2coop_files");
        AppDomain.CurrentDomain.UnhandledException += (_, e) => { Console.WriteLine(e.ExceptionObject); Failed(); Environment.Exit(1); };
        AppDomain.CurrentDomain.ProcessExit += (_, _) => { if (Code == -1) Failed(); };  // a self-check of Program.cs
        Directory.CreateDirectory(home);
        try { one.WaitOne(); } catch (AbandonedMutexException) { }  // the one before was closed halfway
        if (done = InPlace()) return;  // before the log: it keeps the last real run
        var log = TextWriter.Synchronized(new PrepareLog(LogPath, Progress, game == null ? screen : null));
        Console.SetOut(log);
        Console.SetError(log);
    }

    // To the game. Its end of the line is gone when the player has closed it: this ends too, and the next start begins again.
    void Tell(string line)
    {
        try { game?.WriteLine(line); }
        catch (IOException) { Code = 2; Environment.Exit(2); }
    }

    void Progress()
    {
        if (!early || Math.Min(++lines * 100 / LogLines, 99) is var now && now == percent) return;
        percent = now;
        Tell($"{percent} {step}");
    }

    void Failed() => Stop("KH2 Coop couldn't prepare its files.\nDouble-click 'Send logs.bat' in the KH2 Coop folder:\nthe zip it makes on your Desktop says why.");

    // False, for Begin. The game shows it, and closes when the player has read it.
    bool Stop(string what)
    {
        Code = 1;
        if (told) return false;
        told = true;
        Console.WriteLine(what);
        Tell("! " + what.Replace('\n', '|'));
        ClearWork();
        return false;
    }

    // Up to 1.2 GB. A virus scanner may hold a file of it for a moment: the next run clears what's left.
    void ClearWork()
    {
        try { if (Directory.Exists(Work)) Directory.Delete(Work, true); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Console.WriteLine($"work folder left: {e.Message}"); }
    }

    public void Step(string what)
    {
        Console.WriteLine((step = what) + "...");
        if (early) Tell($"{percent} {step}");
    }

    // True: make Roxas too, then Finish. False: done already, or it can't be done (Code).
    public bool Begin()
    {
        if (done) return false;
        if (FindOpenKh() is not { } openkh)
            return Stop("KH2 Coop can't find OpenKH's folder. Close Mods\nManager and leave compiledModPath empty in its\nmods-manager.yml. Then, in its wizard, remove and\ninstall Panacea again, and click Build.");
        var settings = new DeserializerBuilder().Build().Deserialize<Dictionary<string, object?>>(File.ReadAllText(Path.Combine(openkh, "mods-manager.yml"))) ?? [];
        // before: the name an older Mods Manager wrote (OpenKH's ConfigurationService still reads it).
        string Setting(string name, string before, string usual) => (settings.GetValueOrDefault(name) ?? settings.GetValueOrDefault(before)) is string { Length: > 0 } own
            ? Path.GetFullPath(own, openkh) : Path.Combine(openkh, usual);
        Data = Path.Combine(Setting("extractedGameDataPath", "gameDataPath", "data"), "kh2");
        Console.WriteLine($"OpenKH: {openkh}\ngame files: {Data}\nmod: {mod}");
        if (!File.Exists(Path.Combine(Data, "obj", "P_EX200.mset")))
            return Stop("KH2 Coop needs the game files OpenKH extracts.\nIn Mods Manager: Settings, Run wizard, extract\nKingdom Hearts II. Then start the game again.");
        if (!File.Exists(Path.Combine(Data, "remastered", "obj", "P_EX110.mdlx", "-0.dds")) || !Directory.Exists(Path.Combine(Data, "remastered", "menu")))
            return Stop("KH2 Coop needs the game's HD pictures too.\nIn Mods Manager: Settings, Run wizard, extract again\nwith 'Skip Extracting Remastered Files' not ticked.\nThen start the game again.");

        // The enabled mods, the top one first; ours (it has the DLL) doesn't count.
        var (list, folder) = (Path.Combine(openkh, "mods-KH2.txt"), Path.Combine(Setting("installedModsPath", "modCollectionPath", "mods"), "kh2"));
        if (!Directory.Exists(folder)) folder = Path.Combine(Path.GetDirectoryName(folder)!, "mods", "kh2");  // an older one's own folder
        var mods = File.Exists(list) ? File.ReadAllLines(list).Where(l => l.Trim() != "").Select(l => Path.Combine(folder, l.Trim()))
            .Where(m => !File.Exists(Path.Combine(m, "kh2coop.dll"))).ToList() : [];
        labels = new Labels(Data, mods, Path.Combine(Work, "store"));
        if (StillGood() is { } made)
        {
            Console.WriteLine("made before from the same files: only put in place");
            PutInPlace(made);
            return false;
        }
        ClearWork();  // of a run closed halfway, before the space is counted
        if (new DriveInfo(Path.GetPathRoot(home)!).AvailableFreeSpace is var free && free < 2L << 30)
            return Stop($"KH2 Coop needs 2 GB free on drive {Path.GetPathRoot(home)![..2]} to prepare its\nfiles, and {free >> 20} MB are free there. Free some space,\nthen start the game again.");
        Code = -1;  // until Finish
        Directory.CreateDirectory(Path.Combine(Work, "store", "obj"));
        return true;
    }

    // The part the game's start waits for, before its own box can show anything. It reads the character table and the title's
    // pictures too early for the rest of this run, and Panacea lists the names it doesn't know once, before the game's window
    // (F1622, F1623): empty files keep them for Roxas's. rows: his character rows.
    public void Early(List<Objentry> rows)
    {
        Step("The title's label");
        labels!.Title();
        File.Delete(Ready);
        var store = Path.Combine(Work, "store");
        foreach (var picture in Directory.GetFiles(store, "*.png", SearchOption.AllDirectories)) Link(picture, Path.Combine(mod, Path.GetRelativePath(store, picture)));
        using (var f = File.Create(Rows)) Objentry.Write(f, rows);
        AddRows();
        standIns = rows.Select(r => $"obj/{r.ModelName}.mdlx").Concat(rows
            .Where(r => File.Exists(Path.Combine(Data, "obj", r.ModelName.Replace("_RX", "") + ".a.us"))).Select(r => $"obj/{r.ModelName}.a.us")).ToHashSet();
        Directory.CreateDirectory(Path.Combine(mod, "obj"));
        foreach (var name in standIns.Select(n => Path.Combine(mod, n)).Where(n => !File.Exists(n))) File.Create(name).Dispose();
        early = true;
        Tell("early");
        Step("Motions and pictures");
        Msets.Make(Data, Path.Combine(store, "obj"));
        pictures = Task.Run(labels.Others);  // beside Roxas: together they take little more than he does alone
    }

    // roxas: Program.cs's look folder; names: each different file of it, with every name it goes by.
    public int Finish(string roxas, List<List<string>> names)
    {
        pictures!.GetAwaiter().GetResult();
        if (!standIns.SetEquals(names.SelectMany(n => n).Where(n => n.StartsWith("obj/")))) throw new InvalidDataException("the names kept for Roxas aren't those of his files");
        Step("Putting everything in place");
        var store = Path.Combine(Work, "store");
        var files = MotionSets.Select(m => "obj/" + m).Concat(Directory.GetFiles(store, "*.png", SearchOption.AllDirectories)
            .Select(p => Path.GetRelativePath(store, p).Replace('\\', '/'))).Select(f => new List<string> { f }).ToList();
        foreach (var n in names)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(Path.Combine(store, n[0]))!);
            File.Move(Path.Combine(roxas, n[0]), Path.Combine(store, n[0]));
            files.Add(n);
        }
        File.Delete(MadeList);
        if (Directory.Exists(Store)) Directory.Delete(Store, true);
        for (var tries = 1; ; tries++)  // a scanner looking at one of the new files stops the move for a moment
            try { Directory.Move(store, Store); break; }
            catch (Exception e) when (tries < 20 && e is IOException or UnauthorizedAccessException) { Thread.Sleep(500); }
        var inputs = GameFiles.ToDictionary(g => g, g => Print(Path.Combine(Data, g)));
        foreach (var (name, path) in labels!.Used) inputs["picture " + name] = Print(path);
        var made = new Made(Tool, inputs, files.Select(n => new FileInfo(Path.Combine(Store, n[0])) is var i ? new Item(n[0], i.Length, i.LastWriteTimeUtc.Ticks, n) : null!).ToList());
        PutInPlace(made);
        File.WriteAllText(MadeList, JsonSerializer.Serialize(made));
        ClearWork();
        Console.WriteLine($"done: {made.Items.Count} files, {made.Items.Sum(i => i.Size) >> 20} MB, for {made.Items.Sum(i => i.Names.Count)} names");
        return Code = 0;
    }

    static string Tool => typeof(Prepare).Module.ModuleVersionId.ToString();  // another build of this program makes them again
    static string Print(string? path) => new FileInfo(path is null or "" ? "none" : path) is { Exists: true } i ? $"{i.FullName}|{i.Length}|{i.LastWriteTimeUtc.Ticks}" : "";

    // What was made before, when this program, the game's files, the texture mods and the store are all still the same.
    Made? StillGood()
    {
        if (!File.Exists(MadeList) || !File.Exists(Rows)) return null;
        Made? made;
        try { made = JsonSerializer.Deserialize<Made>(File.ReadAllText(MadeList)); } catch (JsonException) { return null; }
        return made != null && made.Tool == Tool
            && made.Inputs.All(i => Print(i.Key.StartsWith("picture ") ? labels!.Source(i.Key[8..]) : Path.Combine(Data, i.Key)) == i.Value)
            && made.Items.All(i => new FileInfo(Path.Combine(Store, i.File)) is { Exists: true } f && f.Length == i.Size && f.LastWriteTimeUtc.Ticks == i.Time)
            ? made : null;
    }

    // As src/dll/game_files.cpp checks it.
    bool InPlace() => File.Exists(Ready) && File.ReadAllLines(Ready) is { Length: > 0 } lines && lines.All(l => l.Split(' ', 2) is [var size, var name]
        && new FileInfo(Path.Combine(mod, name)) is { Exists: true } f && f.Length.ToString() == size);

    [DllImport("kernel32", CharSet = CharSet.Unicode)] static extern bool CreateHardLinkW(string name, string existing, nint security);

    void PutInPlace(Made made)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(Ready)!);
        File.Delete(Ready);
        var names = new List<string>();
        foreach (var item in made.Items)
            foreach (var name in item.Names)
            {
                var (from, to) = (Path.Combine(Store, item.File), Path.Combine(mod, name));
                if (new FileInfo(to) is { Exists: true, Length: > 0 } there && there.Length != item.Size) Console.WriteLine($"{name}: ours in place of another mod's");
                Link(from, to);
                names.Add(name);
            }
        AddRows();
        File.WriteAllLines(Ready, names.Append(Table).Select(n => $"{new FileInfo(Path.Combine(mod, n)).Length} {n}"));
    }

    static void Link(string from, string to)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(to)!);
        File.Delete(to);
        if (!CreateHardLinkW(to, from, 0)) File.Copy(from, to);  // a drive without hard links (exFAT)
    }

    // Roxas's rows go into the table the Build left, which has other mods' rows, or else the game's own: sorted by id and
    // with nothing after them, as OpenKH's own list patch writes it (F1491).
    void AddRows()
    {
        var table = Path.Combine(mod, Table);
        var rows = ReadTable(File.Exists(table) ? table : Path.Combine(Data, Table)).ToDictionary(r => r.ObjectId);
        var had = rows.Count;
        foreach (var r in ReadTable(Rows)) rows[r.ObjectId] = r;
        using (var f = File.Create(table + ".new")) Objentry.Write(f, rows.Values.OrderBy(r => r.ObjectId));
        File.Move(table + ".new", table, true);  // whole or not at all: the next start reads it again
        Console.WriteLine($"character table: {had} rows, now {rows.Count}");
    }

    static List<Objentry> ReadTable(string path) => Objentry.Read(new MemoryStream(File.ReadAllBytes(path)));

    // OpenKH's folder: above the mod folder, unless its settings file was changed by hand to build elsewhere.
    string? FindOpenKh()
    {
        static bool Is(string folder) => File.Exists(Path.Combine(folder, "mods-manager.yml"));
        if (Environment.GetEnvironmentVariable("KH2COOP_OPENKH") is { } bench) return Is(bench) ? bench : null;
        for (var d = new DirectoryInfo(mod); d != null; d = d.Parent)
            if (Is(d.FullName)) return d.FullName;
        return null;
    }
}

// prepare.log, with the time of each line; every line also moves the percentage, and goes to a console's run's screen.
class PrepareLog(string path, Action onLine, TextWriter? screen) : StringWriter
{
    // Shared: a tool whose game was just closed can still have it open when the next start's tool begins.
    readonly StreamWriter file = new(new FileStream(path, FileMode.Create, FileAccess.Write, FileShare.ReadWrite)) { AutoFlush = true };

    public override void WriteLine(string? line)
    {
        try { file.WriteLine($"{DateTime.Now:HH:mm:ss.fff} {line}"); } catch (IOException) { }  // a full disk: the game still says why
        screen?.WriteLine(line);
        onLine();
    }

    public override void WriteLine(object? value) => WriteLine(value?.ToString());
}
