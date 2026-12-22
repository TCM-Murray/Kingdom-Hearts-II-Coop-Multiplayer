using System.Diagnostics;
using System.Numerics;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Runtime.Loader;

namespace SceneEditor;

// "Cutscene editor.bat"              the editor
//   --shot <scene> <frame,...> <out>  pictures of a scene, no window to click (out_<frame>.png)
//   --scan <scene,...> | <k>/<n>      where Roxas stands in someone; overlaps.txt is all n parts' lines, sorted
//   --speed <scene> <frame> [2|4]     plays 10 seconds from there, so many times as fast, and tells how smoothly
//   --survey                          counts: scenes with a path, a turn, a move over a cut
//   --check                           self-test
static class Program
{
    static string Setting(string key) => Assembly.GetExecutingAssembly().GetCustomAttributes<AssemblyMetadataAttribute>().First(a => a.Key == key).Value;
    public static readonly string OpenKh = Setting("OpenKh"), Repo = Path.GetFullPath(Setting("Repo"));

    [STAThread]
    static int Main(string[] args)
    {
        AssemblyLoadContext.Default.Resolving += (context, name) =>
        {
            var file = Path.Combine(OpenKh, "Apps", name.Name + ".dll");
            return File.Exists(file) ? context.LoadFromAssemblyPath(file) : null;
        };
        AssemblyLoadContext.Default.ResolvingUnmanagedDll += (_, name) =>
        {
            foreach (var n in new[] { name, name + ".dll", "lib" + name })
            {
                var file = Path.Combine(OpenKh, "Apps", "runtimes", "win-x64", "native", n);
                if (File.Exists(file)) return NativeLibrary.Load(file);
            }
            return 0;
        };
        return Editor.Run(args);
    }
}
