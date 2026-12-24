// The players' run ("Prepare game files.bat" in the mod's folder; tools/deploy.py's too): the package has nothing from the
// game in it, so this makes those files on each PC from the player's own extracted game files, next to mod.yml, which names
// them: Sora's and the Keyblade's motion sets (Msets.cs), the pictures (Labels.cs) and Roxas (Program.cs).
//   prepare                            the mod folder is the one this program's folder is in
//   prepare <openkh> <out> [quick]     quick: without Roxas (deploy.py: he changes rarely and takes the longest)
// Nothing in the mod folder is touched until everything is made. The steps' own lines go to prepare.log.
using YamlDotNet.Serialization;

class Prepare
{
    readonly TextWriter screen = Console.Out;
    readonly string openkh, mod, work;
    readonly bool quick;
    bool done, told;
    public string Data { get; private set; } = "";
    public bool WithRoxas => !quick;
    public string RoxasOut => Path.Combine(work, "roxas");
    string Made => Path.Combine(work, "made");
    string LogPath => Path.Combine(mod, "prepare.log");

    // Null when this is a developer's run of make_roxas alone.
    public static Prepare? From(string[] args) => args.Length > 0 && args[0] == "prepare" ? new Prepare(args[1..]) : null;

    Prepare(string[] args)
    {
        mod = Path.GetFullPath(args.Length > 1 ? args[1] : Path.Combine(AppContext.BaseDirectory, ".."));
        quick = args.Length > 2 && args[2] == "quick";
        work = Path.Combine(mod, "prepare_work");
        openkh = args.Length > 0 ? args[0] : "";
        for (var d = new DirectoryInfo(mod); openkh == "" && d != null; d = d.Parent)
            if (File.Exists(Path.Combine(d.FullName, "mods-manager.yml"))) openkh = d.FullName;
        Directory.CreateDirectory(mod);
        var log = new StreamWriter(LogPath) { AutoFlush = true };
        Console.SetOut(log);
        Console.SetError(log);
        AppDomain.CurrentDomain.UnhandledException += (_, e) => { log.WriteLine(e.ExceptionObject); Failed(); Environment.Exit(1); };
        AppDomain.CurrentDomain.ProcessExit += (_, _) => { if (!done) Failed(); };
    }

    void Failed()
    {
        if (told) return;
        told = true;
        try { Directory.Delete(work, true); } catch (IOException) { }  // up to 1.2 GB; the next run clears what's left
        screen.WriteLine($"\nThis didn't work, and nothing in the mod was changed. What went wrong is in:\n  {LogPath}");
    }

    bool Stop(string what)
    {
        told = true;
        Console.WriteLine(what);
        screen.WriteLine("\n" + what);
        return false;
    }

    public void Say(string line)
    {
        screen.WriteLine(line);
        Console.WriteLine(line);
    }

    // Everything but Roxas. False = said why on the screen.
    public bool Begin()
    {
        if (openkh == "")
            return Stop("OpenKH wasn't found. This folder has to be inside OpenKH's mods folder:\n  <OpenKH folder>\\mods\\kh2\\KH2 Coop\nMove it there and run this again.");
        var settings = new DeserializerBuilder().Build().Deserialize<Dictionary<string, object?>>(File.ReadAllText(Path.Combine(openkh, "mods-manager.yml"))) ?? [];
        var extracted = settings.GetValueOrDefault("extractedGameDataPath") as string;
        Data = Path.Combine(string.IsNullOrEmpty(extracted) ? Path.Combine(openkh, "data") : Path.GetFullPath(extracted, openkh), "kh2");
        Console.WriteLine($"OpenKH: {openkh}\ngame files: {Data}\nmod: {mod}");
        const string wizard = "In OpenKH's Mods Manager, run the setup wizard again (Settings > Run wizard) and extract Kingdom Hearts II";
        if (!File.Exists(Path.Combine(Data, "obj", "P_EX200.mset")))
            return Stop($"The game's files haven't been extracted yet (looked in {Data}).\n{wizard}. Then run this again.");
        if (!File.Exists(Path.Combine(Data, "remastered", "obj", "P_EX110.mdlx", "-0.dds")) || !Directory.Exists(Path.Combine(Data, "remastered", "menu")))
            return Stop($"The game's HD pictures haven't been extracted (looked in {Data}\\remastered).\n{wizard},\nwith \"Skip Extracting Remastered Files\" NOT ticked. Then run this again.");
        const long need = 2L << 30;
        var free = new DriveInfo(Path.GetPathRoot(mod)!).AvailableFreeSpace;
        if (!quick && free < need)
            return Stop($"Drive {Path.GetPathRoot(mod)} has {free >> 20} MB free. This needs 2 GB while it works (about 250 MB stay).");
        if (Directory.Exists(work)) Directory.Delete(work, true);
        Directory.CreateDirectory(Made);
        Say("1 of 3: motions...");
        Msets.Make(Data, Made);
        Say("2 of 3: title screen, Gummi and mission pictures...");
        var list = Path.Combine(openkh, "mods-KH2.txt");  // the enabled mods, the top one wins
        var mods = File.Exists(list) ? File.ReadAllLines(list).Select(l => l.Trim()).Where(l => l != "" && l != "KH2 Coop")
            .Select(l => Path.GetFullPath(Path.Combine(openkh, "mods", "kh2", l))).Where(p => p != mod).ToList() : [];
        new Labels(Data, mods, Made).Make();
        if (!quick) Say("3 of 3: Roxas, about half a minute...");
        return true;
    }

    // Puts what was made in the mod folder and checks that every file mod.yml names is there.
    public int Finish()
    {
        if (!quick)
        {
            Directory.Move(Path.Combine(RoxasOut + "_mod", "roxas"), Path.Combine(Made, "roxas"));
            File.Move(Path.Combine(RoxasOut + "_mod", "roxas_objentry.yml"), Path.Combine(Made, "roxas_objentry.yml"));
        }
        foreach (var path in Directory.GetFileSystemEntries(Made))
        {
            var to = Path.Combine(mod, Path.GetFileName(path));
            if (Directory.Exists(to)) Directory.Delete(to, true);
            if (Directory.Exists(path)) Directory.Move(path, to);
            else File.Move(path, to, overwrite: true);
        }
        Directory.Delete(work, true);
        done = true;
        Console.WriteLine("libraries: " + string.Join(", ", AppDomain.CurrentDomain.GetAssemblies().Select(a => a.GetName()).Where(n => !n.Name!.StartsWith("System")).Select(n => $"{n.Name} {n.Version}").Order()));
        var yml = Path.Combine(mod, "mod.yml");
        if (!File.Exists(yml)) return 0;  // deploy.py's folder: it writes mod.yml from these files
        var missing = Sources(new DeserializerBuilder().Build().Deserialize<Dictionary<string, object?>>(File.ReadAllText(yml))["assets"])
            .Where(s => !File.Exists(Path.Combine(mod, s))).ToList();
        if (missing.Count > 0)
        {
            Stop($"{missing.Count} files the mod needs are still missing, for example {missing[0]}.\nSend prepare.log (it's in this folder) to whoever gave you the mod.");
            Console.WriteLine(string.Join("\n", missing));
            return 1;
        }
        Say("\nDone. Now open OpenKH's Mods Manager, tick KH2 Coop and press Build.");
        return 0;
    }

    // The file names under every "source:" of mod.yml.
    static IEnumerable<string> Sources(object? node, bool source = false) => node switch
    {
        Dictionary<object, object?> map => (source && !map.ContainsKey("source") && map.GetValueOrDefault("name") is string name ? [name] : Enumerable.Empty<string>())
            .Concat(map.SelectMany(p => Sources(p.Value, p.Key is "source"))),
        List<object?> list => list.SelectMany(n => Sources(n, source)),
        _ => [],
    };
}
