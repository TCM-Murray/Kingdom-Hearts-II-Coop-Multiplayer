using System.Globalization;
using System.Numerics;

namespace SceneEditor;

// A line of cutscene_moves.txt. Place must give what the DLL's Place gives (src/dll/cutscene_twin.cpp).
public record Placing(float Side, float Forward, float Up, float Turn)
{
    public static readonly Placing None = new(0, 0, 0, 0), Automatic = new(90, 0, 0, 0);  // kSideStep: Roxas with no line

    // In the script's axes: -y is up, the facing is degrees about y.
    public (Vector3 At, float Facing) Place(Vector3 at, float facing)
    {
        float r = facing * MathF.PI / 180, sin = MathF.Sin(r), cos = MathF.Cos(r);
        return (at + new Vector3(cos * Side + sin * Forward, -Up, cos * Forward - sin * Side), facing + Turn);
    }
}

// The file, one line per scene and character; every line this tool doesn't change stays as it is.
public class MovesFile
{
    readonly string path;
    readonly List<string> lines;
    public MovesFile(string path)
    {
        this.path = path;
        lines = File.ReadAllLines(path).ToList();
    }

    static (string Scene, string Who, Placing Placing)? Parse(string line)
    {
        var w = line.Split((char[])null, StringSplitOptions.RemoveEmptyEntries);
        if (w.Length != 6 || w[0].StartsWith('#')) return null;
        var v = new float[4];
        for (int i = 0; i < 4; ++i)
            if (!float.TryParse(w[i + 2], NumberStyles.Float, CultureInfo.InvariantCulture, out v[i])) return null;
        return (w[0], w[1], new Placing(v[0], v[1], v[2], v[3]));
    }

    public Dictionary<string, Placing> Of(string scene)
    {
        var found = new Dictionary<string, Placing>(StringComparer.OrdinalIgnoreCase);
        foreach (var p in lines.Select(Parse))
            if (p is { } l && l.Scene == scene) found.TryAdd(l.Who, l.Placing);  // the first counts, as in the DLL
        return found;
    }

    public HashSet<string> Scenes() => lines.Select(Parse).Where(p => p != null).Select(p => p.Value.Scene).ToHashSet();

    public void Save(string scene, IEnumerable<KeyValuePair<string, Placing>> moves, params string[] copies)
    {
        int at = lines.FindIndex(l => Parse(l)?.Scene == scene);
        lines.RemoveAll(l => Parse(l)?.Scene == scene);
        lines.InsertRange(at < 0 ? lines.Count : at, moves.Select(m => string.Create(CultureInfo.InvariantCulture,
            $"{scene} {m.Key} {m.Value.Side} {m.Value.Forward} {m.Value.Up} {m.Value.Turn}")));
        foreach (var file in copies.Prepend(path)) File.WriteAllText(file, string.Join("\n", lines) + "\n");
    }
}
