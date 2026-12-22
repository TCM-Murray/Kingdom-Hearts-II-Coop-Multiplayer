using System.Globalization;
using System.Numerics;

namespace SceneEditor;

// The numbers of a line of cutscene_moves.txt. Place must give what the DLL's Place gives (src/dll/cutscene_twin.cpp).
// Mirror: left and right swapped, about the way the character faces.
public record Placing(float Side, float Forward, float Up, float Turn, bool Mirror = false)
{
    public static readonly Placing None = new(0, 0, 0, 0), Automatic = new(90, 0, 0, 0);  // kSideStep: Roxas with no line
    public static readonly Placing Hidden = new(0, 0, -20000, 0);  // kOutOfSight: a line with hide for its numbers
    public bool Hide => Up == Hidden.Up;

    // In the script's axes: -y is up, the facing is degrees about y.
    public (Vector3 At, float Facing) Place(Vector3 at, float facing)
    {
        float r = facing * MathF.PI / 180, sin = MathF.Sin(r), cos = MathF.Cos(r);
        return (at + new Vector3(cos * Side + sin * Forward, -Up, cos * Forward - sin * Side), facing + Turn);
    }

    // Pulled by this much on the ground (x and z), for a character whose line counts along this facing.
    public Placing Pull(Vector2 by, float facing)
    {
        float r = facing * MathF.PI / 180, sin = MathF.Sin(r), cos = MathF.Cos(r);
        return this with { Side = MathF.Round(Side + cos * by.X - sin * by.Y) + 0f, Forward = MathF.Round(Forward + sin * by.X + cos * by.Y) + 0f };  // + 0: no -0 in the file
    }

    // Another place, counted from this one: beside and before it, along the way it is turned.
    public Placing Then(Placing p)
    {
        float r = Turn * MathF.PI / 180, sin = MathF.Sin(r), cos = MathF.Cos(r);
        return new(Side + cos * p.Side + sin * p.Forward, Forward + cos * p.Forward - sin * p.Side, 0, Turn + p.Turn);
    }
    public Placing Back => new Placing(0, 0, 0, -Turn).Then(new(-Side, -Forward, 0, 0));  // Then(Back) is nowhere
    public Placing Part(float n, Placing to) => new(Side + (to.Side - Side) * n, Forward + (to.Forward - Forward) * n, 0, Turn + (to.Turn - Turn) * n);
    Placing Own(Spot s) => Mirror ? s.Own with { Side = -s.Own.Side, Turn = -s.Own.Turn } : s.Own;

    // Mirrored, or back, on the spot: a motion can hold the body well off the character's place, and the flip is about
    // that place. centre: the body's, in its model's axes, as it is now.
    public Placing Flip(Vector3 centre, Spot s)
    {
        Vector2 Middle(Placing p, float side) => p.Place(s) is var (at, facing) && new Placing(side, centre.Z, 0, 0).Place(at, facing).At is var m ? new(m.X, m.Z) : default;
        var other = this with { Mirror = !Mirror };
        return other.Pull(Middle(this, -centre.X) - Middle(other, centre.X), s.Along);
    }

    // A Turn of the script changes the facing after the place was given. The floor has the last word on the height.
    public (Vector3 At, float Facing) Place(Spot s) => Stand(s) is var (at, facing) ? (s.Ground?.Put(at) ?? at, facing) : default;
    (Vector3 At, float Facing) Stand(Spot s)
    {
        var (at, facing) = (new Placing(s.Walk.X, s.Walk.Z, -s.Walk.Y, 0).Place(Place(s.At, s.Along).At, Turn).At, s.Facing + Turn);  // a walk goes the way he's turned
        if (s.Own == null) return (at, facing);
        if (s.Root is { } root) (at, facing) = (Play.Body(root).Back with { Up = -root.M42 }).Place(at, facing);  // Sora's, not his
        return Own(s).Place(at, facing);
    }
}

// One adjustment for a camera shot only: from its first frame up to, not including, the last number.
public record Shot(string Who, int From, int To, Placing Move)
{
    public bool Has(string who, int frame) => who.Equals(Who, StringComparison.OrdinalIgnoreCase) && frame >= From && frame < To;
}

// A scene's lines. What Of gives is what the DLL's MoveAt gives.
public class SceneLines
{
    public Dictionary<string, Placing> Whole = new(StringComparer.OrdinalIgnoreCase);
    public List<Shot> Shots = new();
    public List<Play> Plays = new();
    public string CloseUps = "";  // "sora" or "roxas": only that one in the close-ups; "": both

    public bool Moved => Whole.Count > 0 || Shots.Count > 0;
    public Placing OfScene(string who) => Whole.GetValueOrDefault(who, who == "roxas" ? Placing.Automatic : Placing.None);
    public Placing Of(string who, int frame) => Shots.Find(s => s.Has(who, frame))?.Move ?? OfScene(who);
    public Placing Shown(string who, int frame) => Of(who, frame) is { Hide: false } p ? p : null;  // null: hidden
    // What a character's line for the whole scene does now, for one shot alone; the scene gets the line from before (null: none).
    public void OnlyIn(string who, int from, int to, Placing before)
    {
        Shots.Add(new(who, from, to, OfScene(who)));
        if (before == null) Whole.Remove(who); else Whole[who] = before;
    }
    public bool Any => Whole.Count + Shots.Count + Plays.Count > 0 || CloseUps != "";
    public SceneLines Copy() => new() { Whole = new(Whole, Whole.Comparer), Shots = new(Shots), Plays = new(Plays), CloseUps = CloseUps };

    // The model a Sora actor's twin or original stands at, with the close-up pick; null: not in the scene.
    public Placing OfSora(bool twin, string model, int frame) => (Scene.IsCloseUp(model), CloseUps, twin) switch
    {
        (true, "sora", true) or (true, "roxas", false) => null,
        (true, "roxas", true) => Placing.None,  // alone, in Sora's own spot
        _ => Shown(twin ? "roxas" : "sora", frame),
    };

    public IEnumerable<string> Lines(string scene)
    {
        static string N(Placing p) => p.Hide ? "hide" : string.Create(CultureInfo.InvariantCulture, $"{p.Side} {p.Forward} {p.Up} {p.Turn}");
        static string M(Placing p) => p.Mirror && !p.Hide ? " mirror" : "";
        foreach (var (who, move) in Whole) yield return $"{scene} {who} {N(move)}{M(move)}";
        foreach (var s in Shots.OrderBy(s => s.Who).ThenBy(s => s.From)) yield return $"{scene} {s.Who} {N(s.Move)} {s.From} {s.To}{M(s.Move)}";
        foreach (var p in Plays.OrderBy(p => p.CloseUp).ThenBy(p => p.From)) yield return $"{scene} roxas play {p.Line}";
        if (CloseUps != "") yield return $"{scene} closeup {CloseUps}";
    }
}

// The file; every line this tool doesn't change stays as it is.
public class MovesFile
{
    readonly string path;
    readonly List<string> lines;
    public MovesFile(string path)
    {
        this.path = path;
        lines = File.ReadAllLines(path).ToList();
    }

    // The scene a line is for, and the line put into `into`; null for a comment or a bad line.
    static string Read(string line, SceneLines into)
    {
        var w = line.Split((char[])null, StringSplitOptions.RemoveEmptyEntries);
        if (w.Length < 3 || w[0].StartsWith('#')) return null;
        if (w[1].Equals("closeup", StringComparison.OrdinalIgnoreCase))
        {
            var pick = w[2].ToLowerInvariant();
            if (w.Length != 3 || pick is not ("sora" or "roxas")) return null;
            if (into.CloseUps == "") into.CloseUps = pick;  // the first line counts, as in the DLL
            return w[0];
        }
        if (w[1].Equals("roxas", StringComparison.OrdinalIgnoreCase) && w[2].Equals("play", StringComparison.OrdinalIgnoreCase))
        {
            if (Play.Read(w[3..]) is not { } play) return null;
            if (!into.Plays.Any(p => p.Meets(play))) into.Plays.Add(play);
            return w[0];
        }
        bool mirror = w[^1].Equals("mirror", StringComparison.OrdinalIgnoreCase);
        if (mirror) w = w[..^1];
        else if (w[2].Equals("hide", StringComparison.OrdinalIgnoreCase)) w = new[] { w[0], w[1], "0", "0", Placing.Hidden.Up.ToString(CultureInfo.InvariantCulture), "0" }.Concat(w[3..]).ToArray();
        if (w.Length is not (6 or 8)) return null;
        var v = new float[4];
        for (int i = 0; i < 4; ++i)
            if (!float.TryParse(w[i + 2], NumberStyles.Float, CultureInfo.InvariantCulture, out v[i])) return null;
        var move = new Placing(v[0], v[1], v[2], v[3], mirror);
        if (w.Length == 6) into.Whole.TryAdd(w[1], move);
        else if (!int.TryParse(w[6], out int from) || !int.TryParse(w[7], out int to) || from < 0 || to <= from) return null;
        else if (!into.Shots.Any(s => s.Who.Equals(w[1], StringComparison.OrdinalIgnoreCase) && s.From < to && from < s.To)) into.Shots.Add(new(w[1], from, to, move));
        return w[0];
    }
    static string SceneOf(string line) => Read(line, new());

    public SceneLines Of(string scene) => Of(lines.Where(l => SceneOf(l) == scene));
    public static SceneLines Of(IEnumerable<string> oneScene)
    {
        var found = new SceneLines();
        foreach (var l in oneScene) Read(l, found);
        return found;
    }

    public HashSet<string> Scenes() => lines.Select(SceneOf).Where(s => s != null).ToHashSet();

    public void Save(string scene, SceneLines now, params string[] copies)
    {
        int at = lines.FindIndex(l => SceneOf(l) == scene);
        lines.RemoveAll(l => SceneOf(l) == scene);
        lines.InsertRange(at < 0 ? lines.Count : at, now.Lines(scene));
        foreach (var file in copies.Prepend(path)) File.WriteAllText(file, string.Join("\n", lines) + "\n");
    }
}
