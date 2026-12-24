// The files that hold something of the game, made on each PC from the player's own extracted copy, since the download has
// none: Sora's and the Keyblade's motion sets (Msets.cs), the pictures (Labels.cs) and Roxas (Program.cs).
//   prepare <mod\kh2> [quiet]   the game's start runs it and waits (src/dll/game_files.cpp); quiet: no window (tools/deploy.py)
// What it makes stays in <mod>\kh2coop_files, beside the folder a Mods Manager Build empties, and goes from there to every
// name the game asks for, as hard links: Roxas's files repeat a lot, and a new Build needs no new making. ready.txt, written
// last, lists the files in place with their sizes: the DLL reads it at each start and calls this only when one is missing.
// Exit code: 0 all in place, 1 it couldn't (the player has read why), 2 the player closed the window.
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

    readonly string mod, home;
    readonly bool quiet;
    readonly Mutex one = new(false, "kh2coop_prepare");  // two games started at once: the second waits for the first's files
    PrepareWindow? window;
    Labels? labels;
    Task? pictures;
    readonly bool done;
    bool told;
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
    public static Prepare? From(string[] args) => args.Length > 1 && args[0] == "prepare" ? new Prepare(args[1], args.Contains("quiet")) : null;

    Prepare(string folder, bool quiet)
    {
        this.quiet = quiet;
        mod = Path.GetFullPath(folder);
        home = Path.Combine(Path.GetDirectoryName(mod)!, "kh2coop_files");
        // Before anything that can fail: any exit code but 0, 1 or 2 makes the DLL say that .NET is missing.
        AppDomain.CurrentDomain.UnhandledException += (_, e) => { Console.WriteLine(e.ExceptionObject); Failed((e.ExceptionObject as Exception)?.Message); Environment.Exit(1); };
        AppDomain.CurrentDomain.ProcessExit += (_, _) => { if (Code == -1 && window is not { GivenUp: true }) Failed(); };  // a self-check of Program.cs
        Directory.CreateDirectory(home);
        try { one.WaitOne(); } catch (AbandonedMutexException) { }  // the one before was closed halfway
        if (done = InPlace()) return;  // before the log: it keeps the last real run
        var screen = Console.Out;
        var log = TextWriter.Synchronized(new PrepareLog(LogPath, line => window?.Progress(line), quiet ? screen : null));
        Console.SetOut(log);
        Console.SetError(log);
    }

    void Failed(string? why = null) => Stop($"KH2 Coop couldn't prepare its files.\n\n{(why == null ? "" : why + "\n\n")}More about it is in this file; send it to whoever gave you the mod:\n{LogPath}");

    // False, for Begin: the player reads it, closes the window, and the game closes.
    bool Stop(string what)
    {
        Code = 1;
        if (told) return false;
        told = true;
        Console.WriteLine(what);
        if (!quiet) (window ??= PrepareWindow.Open()).Message(what + "\n\nThe game closes now; nothing in it was changed. To play without KH2 Coop until then, untick it in Mods Manager and click Build.");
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
        Console.WriteLine(what + "...");
        window?.Step(what);
    }

    // True: make Roxas too, then Finish. False: done already, or it can't be done (Code).
    public bool Begin()
    {
        if (done) return false;
        if (FindOpenKh() is not { } openkh)
            return Stop("OpenKH wasn't found.\n\nKH2 Coop makes its files from the game files that OpenKH's Mods Manager extracted. Start the game again and choose OpenKH's folder: the one with mods-manager.yml in it.");
        var settings = new DeserializerBuilder().Build().Deserialize<Dictionary<string, object?>>(File.ReadAllText(Path.Combine(openkh, "mods-manager.yml"))) ?? [];
        // before: the name an older Mods Manager wrote (OpenKH's ConfigurationService still reads it).
        string Setting(string name, string before, string usual) => (settings.GetValueOrDefault(name) ?? settings.GetValueOrDefault(before)) is string { Length: > 0 } own
            ? Path.GetFullPath(own, openkh) : Path.Combine(openkh, usual);
        Data = Path.Combine(Setting("extractedGameDataPath", "gameDataPath", "data"), "kh2");
        Console.WriteLine($"OpenKH: {openkh}\ngame files: {Data}\nmod: {mod}");
        const string wizard = "In OpenKH's Mods Manager, open Settings > Run wizard and extract Kingdom Hearts II";
        if (!File.Exists(Path.Combine(Data, "obj", "P_EX200.mset")))
            return Stop($"KH2 Coop needs the game files that OpenKH extracts, and they aren't there yet.\n\n{wizard}. Then start the game again.\n\nLooked in: {Data}");
        if (!File.Exists(Path.Combine(Data, "remastered", "obj", "P_EX110.mdlx", "-0.dds")) || !Directory.Exists(Path.Combine(Data, "remastered", "menu")))
            return Stop($"KH2 Coop needs the game's HD pictures, and OpenKH hasn't extracted them.\n\n{wizard} again, with \"Skip Extracting Remastered Files\" NOT ticked. Then start the game again.\n\nLooked in: {Path.Combine(Data, "remastered")}");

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
            return Stop($"KH2 Coop needs 2 GB free on drive {Path.GetPathRoot(home)} while it prepares its files (about 250 MB stay in use). It has {free >> 20} MB.\n\nFree some space, then start the game again.");
        Code = -1;  // until Finish
        if (!quiet) window ??= PrepareWindow.Open();
        Directory.CreateDirectory(Path.Combine(Work, "store", "obj"));
        Step("Motions and pictures");
        Msets.Make(Data, Path.Combine(Work, "store", "obj"));
        pictures = Task.Run(labels.Make);  // beside Roxas: together they take little more than he does alone
        return true;
    }

    // roxas: Program.cs's look folder; names: each different file of it, with every name it goes by; rows: his character rows.
    public int Finish(string roxas, IEnumerable<List<string>> names, List<Objentry> rows)
    {
        pictures!.GetAwaiter().GetResult();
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
        using (var f = File.Create(Rows)) Objentry.Write(f, rows);
        var inputs = GameFiles.ToDictionary(g => g, g => Print(Path.Combine(Data, g)));
        foreach (var (name, path) in labels!.Used) inputs["picture " + name] = Print(path);
        var made = new Made(Tool, inputs, files.Select(n => new FileInfo(Path.Combine(Store, n[0])) is var i ? new Item(n[0], i.Length, i.LastWriteTimeUtc.Ticks, n) : null!).ToList());
        PutInPlace(made);
        File.WriteAllText(MadeList, JsonSerializer.Serialize(made));
        ClearWork();
        Console.WriteLine($"done: {made.Items.Count} files, {made.Items.Sum(i => i.Size) >> 20} MB, for {made.Items.Sum(i => i.Names.Count)} names");
        Code = 0;
        window?.Done();
        return 0;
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
                Directory.CreateDirectory(Path.GetDirectoryName(to)!);
                if (new FileInfo(to) is { Exists: true } there && there.Length != item.Size) Console.WriteLine($"{name}: ours in place of another mod's");
                File.Delete(to);
                if (!CreateHardLinkW(to, from, 0)) File.Copy(from, to);  // a drive without hard links (exFAT)
                names.Add(name);
            }
        // Roxas's rows go into the table the Build left, which has other mods' rows, or else the game's own: sorted by id and
        // with nothing after them, as OpenKH's own list patch writes it (F1491).
        var table = Path.Combine(mod, Table);
        var rows = ReadTable(File.Exists(table) ? table : Path.Combine(Data, Table)).ToDictionary(r => r.ObjectId);
        var had = rows.Count;
        foreach (var r in ReadTable(Rows)) rows[r.ObjectId] = r;
        using (var f = File.Create(table + ".new")) Objentry.Write(f, rows.Values.OrderBy(r => r.ObjectId));
        File.Move(table + ".new", table, true);  // whole or not at all: the next start reads it again
        Console.WriteLine($"character table: {had} rows, now {rows.Count}");
        File.WriteAllLines(Ready, names.Append(Table).Select(n => $"{new FileInfo(Path.Combine(mod, n)).Length} {n}"));
    }

    static List<Objentry> ReadTable(string path) => Objentry.Read(new MemoryStream(File.ReadAllBytes(path)));

    // OpenKH's folder: above the mod folder, unless Mods Manager was told to build elsewhere; then the player shows it once.
    string? FindOpenKh()
    {
        static bool Is(string folder) => File.Exists(Path.Combine(folder, "mods-manager.yml"));
        if (Environment.GetEnvironmentVariable("KH2COOP_OPENKH") is { } bench) return Is(bench) ? bench : null;
        for (var d = new DirectoryInfo(mod); d != null; d = d.Parent)
            if (Is(d.FullName)) return d.FullName;
        var kept = Path.Combine(home, "openkh.txt");
        if (File.Exists(kept) && File.ReadAllText(kept) is var before && Is(before)) return before;
        if (quiet) return null;
        window = PrepareWindow.Open();
        while (window.PickFolder("Choose OpenKH's folder: the one with mods-manager.yml in it") is { } picked)
        {
            if (!Is(picked) && Path.GetDirectoryName(picked) is { } above) picked = above;  // its Apps folder has the program
            if (!Is(picked)) continue;
            File.WriteAllText(kept, picked);
            return picked;
        }
        return null;
    }
}
