using System.Numerics;
using OpenKh.Engine;

namespace SceneEditor;

// Where Roxas stands in someone the camera shows, from the drawn poses, and a spot where he doesn't.
public class Checker
{
    // Points: the bones, one per 12 units of room, around the character's place and before its facing.
    record Body(int Id, string Name, bool Sora, Spot Spot, Vector3[] Points, float Radius, Vector3 Centre);
    record Moment(int Frame, Camera View, List<Body> Bodies);
    public record Overlap(int Frame, string Who, float Share);

    const float Touch = 10, Least = 0.15f;  // units between bones that count as one spot; the share of Roxas that makes an overlap
    readonly List<Moment> moments = new();
    public readonly float Step;  // seconds between two moments
    readonly Func<int, string, Spot, Body> body;
    readonly Dictionary<(int, string, float), Body> own = new();  // Roxas in an animation of his own
    readonly Scene scene;

    public Checker(Scene scene, Poser poser, Func<string, string> wears)
    {
        this.scene = scene;
        body = (id, name, spot) =>
        {
            var bones = poser.Bones(id, wears(name), scene.AnimationFolder(id), spot);
            if (bones == null) return null;
            var points = bones.Select(b => b.Translation).DistinctBy(p => ((int)(p.X / 12), (int)(p.Y / 12), (int)(p.Z / 12))).ToArray();
            return new(id, name, Scene.IsSora(name), spot, points, points.Max(p => new Vector2(p.X, p.Z).Length()), Stage.Centre(bones));
        };
        int step = Math.Max(10, scene.End / 300);
        Step = step / 30f;
        for (int frame = step / 2; frame < scene.End; frame += step)
        {
            if (scene.Camera(frame) is not { } c) continue;
            var bodies = new List<Body>();
            foreach (var (id, name) in scene.Actors)
            {
                if (!"PNBMHA".Contains(name[0]) || name.Contains("WEAPON")) continue;  // people and monsters, not things
                var spot = scene.At(id, frame);
                if (!spot.Shown || spot.Holder >= 0 || spot.At.LengthSquared() < 1) continue;
                if (body(id, name, spot) is { } b) bodies.Add(b);
            }
            if (bodies.Any(b => b.Sora)) moments.Add(new(frame, See(c.At, c.Look, c.Fov), bodies));
        }
    }

    static Camera See(Vector3 at, Vector3 look, float fov) => new()  // as Kh2Field.SetCamera
    {
        AspectRatio = 16 / 9f, IsEventMode = true, FieldOfView = fov * MathF.PI / 180,
        CameraPosition = new(-at.X, at.Y, at.Z), CameraLookAt = new(-look.X, look.Y, look.Z),
    };
    static Vector3 Eye(Camera c) => new(-c.CameraPosition.X, c.CameraPosition.Y, c.CameraPosition.Z);
    static bool Sees(Camera c, Vector3 p)
    {
        var v = Vector4.Transform(new Vector4(p, 1), c.World * c.Projection);
        return v.W > 0 && Math.Abs(v.X) < v.W && Math.Abs(v.Y) < v.W;
    }

    static (Vector3 At, Matrix4x4 Turn) Stand(Body b, Placing p)  // as Stage.Pose draws it
    {
        var (at, facing) = p.Place(b.Spot);
        var turn = Matrix4x4.CreateRotationX(b.Spot.Ground?.Tilt(at, facing) ?? 0) * Matrix4x4.CreateRotationY((180 - facing) * MathF.PI / 180);
        return (new(at.X, -at.Y, -at.Z), p.Mirror ? Stage.Mirror * turn : turn);
    }
    static Vector3 Middle(Body b, Placing p, float up)  // the body's, which a motion can hold well off its place
    {
        var s = Stand(b, p);
        return Vector3.Transform(new(b.Centre.X, 0, b.Centre.Z), s.Turn) + s.At + new Vector3(0, up, 0);
    }
    static Vector3[] World(Body b, (Vector3 At, Matrix4x4 Turn) s) => b.Points.Select(p => Vector3.Transform(p, s.Turn) + s.At).ToArray();

    // Roxas's body for a Sora actor's: the same, or in the animation a line gives him.
    Body Roxas(Body sora, SceneLines moves, int frame)
    {
        if (moves.Plays.Count == 0) return sora;
        var spot = Play.Twin(moves, scene, sora.Id, frame);
        if (spot.Motion == sora.Spot.Motion && spot.Own == null) return sora;
        lock (own)
        {
            var key = (sora.Id, spot.Motion, spot.MotionFrame);
            if (!own.TryGetValue(key, out var b)) own[key] = b = body(sora.Id, sora.Name, spot with { Blend = 1 }) ?? sora;
            return b with { Spot = spot };
        }
    }

    static Placing Of(Body b, SceneLines moves, int frame) => b.Sora ? moves.OfSora(false, b.Name, frame) : moves.Shown(b.Name, frame);

    // The worst overlap of a moment, on camera or not. roxas: tried instead of his lines, or null.
    (string Who, float Share, bool Seen) Worst(Moment m, SceneLines moves, Placing roxas = null)
    {
        var worst = ("", 0f, false);
        foreach (var sora in m.Bodies.Where(b => b.Sora).Select(b => Roxas(b, moves, m.Frame)))
        {
            bool picked = Scene.IsCloseUp(sora.Name) && moves.CloseUps != "";  // his lines don't count there
            if ((picked ? null : roxas) is not { } move && (move = moves.OfSora(true, sora.Name, m.Frame)) == null) continue;
            var here = Stand(sora, move);
            Vector3[] mine = null;
            foreach (var other in m.Bodies)
            {
                if (Of(other, moves, m.Frame) is not { } its) continue;
                var there = Stand(other, its);
                if (Vector2.Distance(new(here.At.X, here.At.Z), new(there.At.X, there.At.Z)) > sora.Radius + other.Radius) continue;
                mine ??= World(sora, here);
                var theirs = World(other, there);
                var inside = mine.Where(p => theirs.Any(q => Vector3.DistanceSquared(p, q) < Touch * Touch)).ToArray();
                float share = inside.Length / (float)mine.Length;
                if (share > worst.Item2) worst = (other.Name, share, inside.Any(p => Sees(m.View, p)));
            }
        }
        return worst;
    }

    // The moments of a shot with Sora's close-up model on camera, a third of him or more.
    public List<int> CloseUps(int from, int to) => moments.Where(m => m.Frame >= from && m.Frame < to && m.Bodies.Any(b => b.Sora
        && Scene.IsCloseUp(b.Name) && World(b, Stand(b, Placing.None)).Count(p => Sees(m.View, p)) * 3 >= b.Points.Length)).Select(m => m.Frame).ToList();

    public List<Overlap> Overlaps(SceneLines moves)
    {
        var found = new List<Overlap>();
        foreach (var m in moments)
        {
            var (who, share, seen) = Worst(m, moves);
            if (seen && share >= Least) found.Add(new(m.Frame, who, share));
        }
        return found;
    }

    // Tries places around Sora; best first come those free of others, not hiding anyone, on Sora's floor and near him.
    // blocked: whether a wall or a step is between Sora's place and the new one (Stage).
    // shots: one place for these; null: for all that have no line of their own.
    public Placing Suggest(SceneLines moves, (int From, int To)[] shots, Func<Vector3, Vector3, bool> blocked)
    {
        var some = moments.Where(m => shots != null ? shots.Any(s => m.Frame >= s.From && m.Frame < s.To) : !moves.Shots.Any(l => l.Has("roxas", m.Frame))).ToList();
        var now = shots != null ? moves.Of("roxas", shots[0].From) : moves.OfScene("roxas");  // his turn and mirroring stay
        var tries = from away in new[] { 70, 90, 110, 140, 170, 210 }
                    from angle in Enumerable.Range(0, 24)
                    let r = angle * 15 * MathF.PI / 180
                    select now with { Side = MathF.Round(MathF.Cos(r) * away) + 0f, Forward = MathF.Round(MathF.Sin(r) * away) + 0f, Up = 0 };  // + 0: no -0
        var walls = some.SelectMany(m => m.Bodies.Where(b => b.Sora).Select(b => b.Spot))
            .DistinctBy(s => ((int)(s.At.X / 40), (int)(s.At.Z / 40), (int)(s.Along / 30))).Take(12).ToArray();
        // Mirrored, the line that puts his body at a place is another one (Placing.Flip), as it is in the middle of these moments.
        var bodies = some.SelectMany(m => m.Bodies.Where(b => b.Sora)).ToList();
        Placing Line(Placing t) => now.Mirror && bodies.Count > 0 ? (t with { Mirror = false }).Flip(bodies[bodies.Count / 2].Centre, bodies[bodies.Count / 2].Spot) : t;
        return tries.AsParallel().AsOrdered().Select(t => (Line: Line(t), Bad: Badness(t, Line(t), some, moves, walls, blocked))).MinBy(t => t.Bad).Line;
    }

    // t: where his body goes; line: the line that does it.
    float Badness(Placing t, Placing line, List<Moment> some, SceneLines moves, Spot[] walls, Func<Vector3, Vector3, bool> blocked)
    {
        float away = new Vector2(t.Side, t.Forward).Length();
        float bad = Math.Abs(away - 90) * 0.004f + Math.Abs(t.Forward) * 0.002f;
        foreach (var w in walls)
        {
            var (from, to) = (Placing.None.Place(w).At, t.Place(w).At);
            if (blocked(new(from.X, -from.Y, -from.Z), new(to.X, -to.Y, -to.Z))) bad += 20f / walls.Length;
        }
        foreach (var m in some)
        {
            var (_, share, seen) = Worst(m, moves, line);
            if (share >= Least / 2) bad += share * Step * (seen ? 4 : 0.5f);
            var eye = Eye(m.View);
            foreach (var sora in m.Bodies.Where(b => b.Sora).Select(b => Roxas(b, moves, m.Frame)))
            {
                var chest = Middle(sora, line, 100);
                if (!Sees(m.View, chest)) continue;
                if (Vector3.Distance(eye, chest) < 80) bad += 2 * Step;  // in the lens
                foreach (var other in m.Bodies)
                {
                    if (Of(other, moves, m.Frame) is not { } its) continue;
                    var sight = Middle(other, its, 110) - eye;
                    float along = Vector3.Dot(chest - eye, sight) / sight.LengthSquared();
                    if (along is > 0 and < 1 && Vector3.Distance(eye + sight * along, chest) < 35) bad += (other.Sora ? 1 : 0.4f) * Step;
                }
            }
        }
        return bad;
    }
}

// overlaps.txt: what --scan found with everyone at their automatic spots, so the list opens sorted. A line: scene, seconds, frame, who.
public static class Overlaps
{
    public static readonly string File = Path.Combine(Program.Home, "overlaps.txt");
    public record Row(float Seconds, int Frame, string Who);
    public static Dictionary<string, Row> Read()
    {
        var rows = new Dictionary<string, Row>();
        if (!System.IO.File.Exists(File)) return rows;
        var c = System.Globalization.CultureInfo.InvariantCulture;
        foreach (var w in System.IO.File.ReadAllLines(File).Where(l => !l.StartsWith('#')).Select(l => l.Split(' ')))
            if (w.Length == 4) rows[w[0]] = new(float.Parse(w[1], c), int.Parse(w[2], c), w[3]);
        return rows;
    }
}
