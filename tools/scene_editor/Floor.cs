using System.Collections.Concurrent;
using System.Numerics;
using OpenKh.Kh2;

namespace SceneEditor;

// A room's floor, from its map's collision (OpenKH's COCT), in the script's axes: -y is up.
public class Floor
{
    const int Cell = 512;
    readonly Dictionary<(int, int), List<(Vector3 A, Vector3 B, Vector3 C, Plane Plane)>> cells = new();
    static readonly ConcurrentDictionary<string, Lazy<Floor>> all = new();
    public static Floor Of(string room) => all.GetOrAdd(room, _ => new(() => new(Path.Combine(Program.Folders.Data, "map", room + ".map")))).Value;

    Floor(string file)
    {
        if (!File.Exists(file)) return;
        using var f = File.OpenRead(file);
        foreach (var e in Bar.Read(f).Where(e => e.Type == Bar.EntryType.CollisionOctalTree && e.Name.StartsWith("ID_")))
        {
            var map = Coct.Read(e.Stream);
            Vector3 V(int i) => map.VertexList[i] is var v ? new(v.X, v.Y, v.Z) : default;
            foreach (var c in map.Nodes.SelectMany(n => n.Meshes).SelectMany(m => m.Collisions).Where(c => c.Plane.Normal.Y < -0.2f))  // no wall, no ceiling
            {
                Add(V(c.Vertex1), V(c.Vertex2), V(c.Vertex3), c.Plane);
                if (c.Vertex4 >= 0) Add(V(c.Vertex1), V(c.Vertex3), V(c.Vertex4), c.Plane);
            }
        }
    }
    void Add(Vector3 a, Vector3 b, Vector3 c, Plane plane)
    {
        var (from, to) = (Vector3.Min(a, Vector3.Min(b, c)), Vector3.Max(a, Vector3.Max(b, c)));
        for (int x = At(from.X); x <= At(to.X); ++x)
            for (int z = At(from.Z); z <= At(to.Z); ++z)
                (cells.TryGetValue((x, z), out var here) ? here : cells[(x, z)] = new()).Add((a, b, c, plane));
    }
    static int At(float v) => (int)MathF.Floor(v / Cell);

    // The floor nearest to a spot, above or below it, at most `reach` away, and its slope's normal; null: none. Not the highest:
    // a bank or a rock over his head would take him up.
    public (float Y, Vector3 Normal)? Near(Vector3 p, float reach)
    {
        (float Y, Vector3 Normal)? found = null;
        if (!cells.TryGetValue((At(p.X), At(p.Z)), out var tiles)) return null;
        foreach (var (a, b, c, plane) in tiles)
        {
            float Side(Vector3 u, Vector3 v) => (v.X - u.X) * (p.Z - u.Z) - (v.Z - u.Z) * (p.X - u.X);
            float s = Side(a, b), t = Side(b, c), w = Side(c, a);
            if (!(s >= 0 && t >= 0 && w >= 0 || s <= 0 && t <= 0 && w <= 0)) continue;
            float y = -(plane.Normal.X * p.X + plane.Normal.Z * p.Z + plane.D) / plane.Normal.Y;
            if (Math.Abs(y - p.Y) <= (found is { } was ? Math.Abs(was.Y - p.Y) : reach)) found = (y, plane.Normal);
        }
        return found;
    }
}

// The floor under an actor while the scene has it switched on for him (SeqBgcol, F1544). Pushes: a path puts him somewhere
// every frame, so it only lifts him. Front, Back: the marks an animal's model has for its tilt (exe+0x3CD220); 0: upright.
public record Ground(Floor Floor, bool Pushes, float Front, float Back)
{
    // The game's body is a ball 115 up, which the floor pushes out from under it. shortcut: a floor further off is left alone,
    // the game lets him fall to it (F1543); draw that if a scene shows it.
    const float Reach = 115;
    public (float Y, Vector3 Normal)? Under(Vector3 at) => Floor.Near(at, Reach);
    public Vector3 Put(Vector3 at) => Under(at) is { } floor && !(Pushes && floor.Y > at.Y) ? at with { Y = floor.Y } : at;
    // How far he leans forward, down a slope: radians about x, before his facing.
    public float Tilt(Vector3 at, float facing)
    {
        if (Front <= Back) return 0;
        float Y(float forward) => new Placing(0, forward, 0, 0).Place(at, facing).At is var p && Floor.Near(p, 60) is { } floor ? floor.Y : p.Y;
        return MathF.Atan2(Y(Front) - Y(Back), Front - Back);
    }

    // A model's marks: its first is the body, without which the floor does nothing; the next two are the front and the back.
    static readonly ConcurrentDictionary<string, (bool Stands, float Front, float Back)> marks = new();
    public static Ground Of(string room, string model, bool pushes)
    {
        var (stands, front, back) = marks.GetOrAdd(model.StartsWith("ACTOR_SORA") ? "P_EX100" : model, name =>
        {
            var file = Path.Combine(Program.Folders.Data, "obj", name + ".mdlx");
            if (!File.Exists(file)) return default;
            using var f = File.OpenRead(file);
            var found = Bar.Read(f).Where(e => e.Type == Bar.EntryType.ModelCollision).SelectMany(e => ObjectCollision.Read(e.Stream))
                .Where(c => c.Type is ObjectCollision.TypeEnum.BG or ObjectCollision.TypeEnum.BG_PLAYER).ToArray();
            return found.Length > 2 ? (true, -found[1].PositionZ, -found[2].PositionZ) : (found.Length > 0, 0, 0);  // the game's z points back
        });
        return stands ? new(Floor.Of(room), pushes, front, back) : null;
    }
}
