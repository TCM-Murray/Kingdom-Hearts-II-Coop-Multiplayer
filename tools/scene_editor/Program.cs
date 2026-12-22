using System.Diagnostics;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Runtime.Loader;
using System.Windows.Forms;

namespace SceneEditor;

// "Cutscene editor.bat"              the editor
//   --shot <scene> <frame,...> <out>  pictures of a scene, no window to click (out_<frame>.png)
//   --scan <scene,...> | <k>/<n>      where Roxas stands in someone; overlaps.txt is all n parts' lines, sorted
//   --pictures <scene,...> | <k>/<n>  the pages behind "Suggested spots" and "Pick close-ups", for the scenes still to decide
//   --anims [P_EX100]                 the moving pictures behind "Animation...", that model's first
//   --speed <scene> <frame> [2|4]     plays 10 seconds from there, so many times as fast, and tells how smoothly
//   --survey                          counts: scenes with a path, a turn, a move over a cut
//   --check                           self-test
static class Program
{
    static string Setting(string key) => Assembly.GetExecutingAssembly().GetCustomAttributes<AssemblyMetadataAttribute>().First(a => a.Key == key).Value;
    // The version to download (tools/package_editor.py): OpenKH's folder is found or asked for (Setup.cs), and what the
    // editor writes stays beside it. OpenKH's parts load from there, not from the download: one is the PS2 game's own code.
    public static readonly bool Packed = Setting("Repo") == "";
    static readonly string Repo = Packed ? "" : Path.GetFullPath(Setting("Repo"));
    public static readonly string Home = Packed ? AppContext.BaseDirectory : Path.Combine(Repo, "tools", "scene_editor");
    public static readonly string Moves = Path.Combine(Packed ? Home : Path.Combine(Repo, "openkh_mod"), "cutscene_moves.txt");
    public static Folders Folders = new(Setting("OpenKh"));
    public static string Engine => Path.Combine(Folders.OpenKh, "Apps");
    public static readonly string MadeWith = Setting("Release");  // OpenKH's release; "" if it doesn't say

    [STAThread]
    static int Main(string[] args)
    {
        AssemblyLoadContext.Default.Resolving += (context, name) =>
        {
            var file = Path.Combine(Engine, name.Name + ".dll");
            return File.Exists(file) ? context.LoadFromAssemblyPath(file) : null;
        };
        AssemblyLoadContext.Default.ResolvingUnmanagedDll += (_, name) =>
        {
            foreach (var n in new[] { name, name + ".dll", "lib" + name })
            {
                var file = Path.Combine(Engine, "runtimes", "win-x64", "native", n);
                if (File.Exists(file)) return NativeLibrary.Load(file);
            }
            return 0;
        };
        if (!Packed) return Editor.Run(args);
        try
        {
            if (!Setup.Ready(ask: args.Length == 0)) return 1;
            return Editor.Run(args);
        }
        catch (Exception e)  // no console here to show it
        {
            var file = Path.Combine(Home, "error.txt");
            File.WriteAllText(file, $"{DateTime.Now:u} {string.Join(' ', args)}\nOpenKH {Folders.Release}, made with {MadeWith}\n{e}\n");
            if (args.Length == 0) MessageBox.Show($"The editor had to stop: {e.Message}\n\nWhat you saved is safe. Please send this file along when you report it:\n{file}", "Cutscene editor", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 2;
        }
    }
}

// OpenKH's folders, as its Mods Manager keeps them (mods-manager.yml; its ConfigurationService): each can be elsewhere.
class Folders
{
    public readonly string OpenKh, Data, Mod, Mods;  // the game's extracted files, the last Build, the installed mods; KH2's
    public Folders(string openkh)
    {
        OpenKh = openkh;
        var file = Path.Combine(openkh, "mods-manager.yml");
        var set = new Dictionary<string, string>();
        if (openkh != "" && File.Exists(file))
            foreach (var line in File.ReadAllLines(file))
                if (line.IndexOf(": ") is > 0 and var at) set[line[..at]] = line[(at + 2)..].Trim().Trim('\'', '"');
        string Of(string key) => set.GetValueOrDefault(key, "");
        var (built, installed) = (Of("compiledModPath"), Of("installedModsPath"));
        Data = Path.Combine(Of("extractedGameDataPath") is { Length: > 0 } data ? data : Path.Combine(openkh, "data"), "kh2");
        Mod = built != "" && built != installed ? Path.Combine(built, "kh2") : Path.Combine(built != "" ? built : openkh, "mod", "kh2");
        Mods = installed != "" && built != installed ? Path.Combine(installed, "kh2") : Path.Combine(installed != "" ? installed : openkh, "mods", "kh2");
    }

    public string Release => File.Exists(Path.Combine(OpenKh, "openkh-release")) ? File.ReadAllText(Path.Combine(OpenKh, "openkh-release")).Trim() : "";

    // Where the co-op mod has its own cutscene_moves.txt: in its folder (<name> or <author>/<name>), from which a Build
    // makes the one the game reads.
    public string[] ModMoves()
    {
        var found = new List<string>();
        if (Directory.Exists(Mods)) found.AddRange(Directory.GetFiles(Mods, "cutscene_moves.txt", new EnumerationOptions { RecurseSubdirectories = true, MaxRecursionDepth = 2 }));
        if (Directory.Exists(Path.Combine(Mod, "dll"))) found.Add(Path.Combine(Mod, "dll", "cutscene_moves.txt"));
        return found.ToArray();
    }
}
