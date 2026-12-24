// TODO 2.3: writes rooms, objects, motions, items, commands and missions as JSON, from this PC's OpenKH extraction,
// with OpenKH's own readers (Place, AreaDataScript, Objentry, Bar, Item, Msg). Output stays on this PC (build/ is git-ignored).
// Run from the repo root: dotnet run --project tools/catalog [-- <data\kh2> <obj.md> <out dir>]
using System.Text;
using System.Text.Encodings.Web;
using System.Text.Json;
using OpenKh.Kh2;
using OpenKh.Kh2.Ard;
using OpenKh.Kh2.Messages;
using OpenKh.Kh2.SystemData;

var data = args.Length > 0 ? args[0] : @"D:\SteamLibrary\steamapps\common\KINGDOM HEARTS openkh\data\kh2";
var objNames = args.Length > 1 ? args[1] : @"D:\tools\openkh\docs\kh2\dictionary\obj.md";
var outDir = args.Length > 2 ? args[2] : Path.Combine("build", "catalog");
Directory.CreateDirectory(outDir);

Bar ReadBar(string path) { using var fs = File.OpenRead(path); return Bar.Read(fs); }

// Game text: msg/us/sys.bar, ids without the 0x8000 bit (VERIFIED_OFFSETS 4, room names).
var sys = Msg.Read(ReadBar(Path.Combine(data, "msg", "us", "sys.bar")).First(e => e.Type == Bar.EntryType.List).Stream)
    .GroupBy(e => e.Id).ToDictionary(g => g.Key, g => g.First().Data);
string Text(int id) => sys.TryGetValue(id & 0x7FFF, out var d) ? MsgSerializer.SerializeText(Encoders.InternationalSystem.Decode(d)) : null;

// World codes in world-id order (openkh docs/kh2/worlds.md).
string[] worlds = { "zz", "es", "tt", "di", "hb", "bb", "he", "al", "mu", "po", "lk", "lm", "dc", "wi", "nm", "wm", "ca", "tr", "eh" };
Encoding.RegisterProvider(CodePagesEncodingProvider.Instance);
var sjis = Encoding.GetEncoding(932);
// Message ids from msg/us/place.bin (the one the game uses; 00place.bin's ids are from development, e.g. tt25),
// Japanese names from 00place.bin (OpenKH docs/kh2/file/type/place.md).
Dictionary<string, List<Place>> ReadPlaces(string path) { using var fs = File.OpenRead(path); return Place.Read(fs); }
var places = ReadPlaces(Path.Combine(data, "msg", "us", "place.bin"));
var devPlaces = ReadPlaces(Path.Combine(data, "00place.bin"));

// Programs 1..50 come from the save's table, which story flags write (00progress.bin, an entry per world: a u16 offset
// per flag, 0 = no script; there, ops (u8 code, u8 count, count x u16) up to code 0; op 1: room, map, btl, evt each).
var progress = ReadBar(Path.Combine(data, "00progress.bin"));

var rooms = new List<object>();
var missionUse = new SortedDictionary<string, List<string>>(StringComparer.OrdinalIgnoreCase);
for (var w = 0; w < worlds.Length; w++)
{
    var list = places.GetValueOrDefault(worlds[w]) ?? new();
    var dev = devPlaces.GetValueOrDefault(worlds[w]) ?? new();
    var ardRooms = Directory.GetFiles(Path.Combine(data, "ard", "us"), worlds[w] + "??.ard")
        .Select(f => int.TryParse(Path.GetFileNameWithoutExtension(f)[2..], out var n) ? n + 1 : 0);
    var count = ardRooms.Append(list.Count).Append(dev.Count).Max();
    var now = new Dictionary<int, int[]>();  // each room's (map, btl, evt) as the flags so far left it
    var sets = new Dictionary<int, List<int[]>>();  // every different one it had
    foreach (var e in progress.Where(e => e.Name == worlds[w]))
    {
        var b = new byte[e.Stream.Length];
        e.Stream.ReadExactly(b);
        int U16(int at) => BitConverter.ToUInt16(b, at);
        for (int i = 0, end = b.Length; i < end; i += 2)  // the offset table ends where the first script starts
        {
            var at = U16(i);
            if (at == 0) continue;
            end = Math.Min(end, at);
            for (; b[at] != 0; at += 2 + b[at + 1] * 2)
                for (var a = 0; b[at] == 1 && a < b[at + 1]; a += 4)
                {
                    var args4 = Enumerable.Range(a, 4).Select(k => U16(at + 2 + k * 2)).ToArray();
                    var set = now.TryGetValue(args4[0], out var s) ? (int[])s.Clone() : new int[3];
                    for (var k = 0; k < 3; k++)
                        if (args4[k + 1] != 0xFFFF) set[k] = args4[k + 1];
                    now[args4[0]] = set;
                    var had = sets.TryGetValue(args4[0], out var h) ? h : sets[args4[0]] = new();
                    if (!had.Any(set.SequenceEqual)) had.Add(set);
                }
        }
    }
    for (var r = 0; r < count; r++)
    {
        var code = $"{worlds[w]}{r:D2}";
        var ard = Path.Combine(data, "ard", "us", code + ".ard");
        if (r >= list.Count && r >= dev.Count && !File.Exists(ard)) continue;
        var programs = new SortedDictionary<string, SortedDictionary<int, string[]>>();
        if (File.Exists(ard))
            foreach (var e in ReadBar(ard).Where(e => e.Type == Bar.EntryType.AreaDataScript))
            {
                var byId = programs.TryGetValue(e.Name, out var p) ? p : programs[e.Name] = new();
                foreach (var s in AreaDataScript.Read(e.Stream))
                {
                    byId[s.ProgramId] = s.Functions.Select(f => f.ToString()).ToArray();
                    foreach (var m in s.Functions.OfType<AreaDataScript.Mission>())
                        (missionUse.TryGetValue(m.Value, out var u) ? u : missionUse[m.Value] = new()).Add($"{code} {e.Name} {s.ProgramId}");
                }
            }
        rooms.Add(new { world = w, room = r, code, name = r < list.Count ? Text(list[r].MessageId) : null,
                        jp = r < dev.Count ? sjis.GetString(dev[r].Name) : null,
                        has_file = File.Exists(ard), programs,
                        sets = sets.GetValueOrDefault(r) ?? new() });
    }
}

// Objects: the game's 00objentry.bin; English names from OpenKH's dictionary (a lead, not the game's text).
var names = File.ReadLines(objNames).Select(l => l.Split('|')).Where(p => p.Length > 3 && uint.TryParse(p[1].Trim(), out _))
    .GroupBy(p => uint.Parse(p[1].Trim())).ToDictionary(g => g.Key, g => g.First()[3].Trim());
List<Objentry> objs;
using (var fs = File.OpenRead(Path.Combine(data, "00objentry.bin"))) objs = Objentry.Read(fs);
var objects = objs.Select(o => new { id = o.ObjectId, hex = $"{o.ObjectId:X}", type = o.ObjectType.ToString(),
    model = o.ModelName.TrimEnd('\0'), mset = o.AnimationName.TrimEnd('\0'), name = names.GetValueOrDefault(o.ObjectId),
    character = o.NeoStatus, weaponKind = o.NeoMoveset });  // entry +0x4C (the save record's character), +0x4E (exe+0x3EF8B0's kind)

// Motions per mset: motion id = entry index / 4 (OpenKH's MotionSet), each entry with its raw index too: the player's
// actor+0x180 is the motion id, but a chest's 151-153 match raw indexes (VERIFIED_OFFSETS L185).
var motions = new SortedDictionary<string, object>(StringComparer.OrdinalIgnoreCase);
foreach (var mset in objs.Select(o => o.AnimationName.TrimEnd('\0')).Where(s => s.Length > 0).Distinct(StringComparer.OrdinalIgnoreCase))
{
    var path = Path.Combine(data, "obj", mset);
    if (!File.Exists(path)) continue;
    motions[mset] = ReadBar(path).Select((e, i) => (e, i)).Where(x => x.e.Type != Bar.EntryType.Dummy && x.e.Stream.Length > 0)
        .GroupBy(x => x.i / 4).Select(g => new { id = g.Key,
            name = MotionSet.IsNamedMotion(g.Key) ? ((MotionSet.MotionName)g.Key).ToString() : null,
            entries = g.Select(x => new { index = x.i, name = x.e.Name }).ToArray() }).ToArray();
}

// Frame trigger 7 runs the actor's own AI script entry OBJ_ANMATR_CALLBACK (bdx trigger 17) with its two params, at once
// (exe+0x40DD70 case 7 -> exe+0x3E1840; TODO 1.113): per mset, each motion entry that has one, as [frame, param1, param2].
var callbacks = new SortedDictionary<string, object>(StringComparer.OrdinalIgnoreCase);
foreach (var mset in motions.Keys)
{
    var found = ReadBar(Path.Combine(data, "obj", mset)).Select((e, i) => (e, i)).Where(x => x.e.Type == Bar.EntryType.Anb && x.e.Stream.Length > 0)
        .Select(x => (x.i, x.e.Name, t: Bar.Read(x.e.Stream).FirstOrDefault(b => b.Type == Bar.EntryType.MotionTriggers)))
        .Where(x => x.t != null && x.t.Stream.Length > 0)
        .Select(x => new { index = x.i, motion = x.i / 4, name = x.Name,
            calls = new MotionTrigger(x.t.Stream).FrameTriggerList.Where(f => f.Trigger == 7)
                .Select(f => new[] { (int)f.Frame, f.Param1, f.Param2 }).ToArray() })
        .Where(x => x.calls.Length > 0).ToArray();
    if (found.Length > 0) callbacks[mset] = found;
}

// Items (03system.bin 'item'), abilities included (type Ability).
var item = Item.Read(ReadBar(Path.Combine(data, "03system.bin")).First(e => e.Name == "item").Stream);
var items = item.Items.Select(i => new { id = i.Id, hex = $"{i.Id:X}", type = i.Type.ToString(), name = Text(i.Name),
    stat = i.StatEntry, command = i.Command, bag = i.Slot });  // bag: the item row +0x12, its byte in the bag save+0x3580
// Equipment stats (the same table's second part): each stat entry's ability (an equipped weapon's own, TODO 3.27), AP and
// the rest, so an item's 'stat' can be looked up.
var stats = item.Stats.Select(t => new { id = t.Id, ability = t.Ability, abilityHex = $"{t.Ability:X}", attack = t.Attack,
    magic = t.Magic, defense = t.Defense, ap = t.AbilityPoints });

// Commands (03system.bin 'cmd'): every command with its name and fields, RCs among them.
var cmds = Cmd.Read(ReadBar(Path.Combine(data, "03system.bin")).First(e => e.Name == "cmd").Stream)
    .Select(c => new { id = c.Id, name = Text(c.MessageId), execute = c.Execute, argument = c.Argument,
        submenu = c.SubMenu, icon = c.CmdIcon.ToString(), flags = c.Flags.ToString(), receiver = c.CmdReceiver.ToString(),
        camera = c.CmdCamera.ToString(), action = c.CmdAction.ToString(), range = c.Range, reaction_count = c.ReactionCount,
        group = c.Group }).ToList();

// Missions: every msn/us file, with the room programs that name it.
var msnDir = Path.Combine(data, "msn", "us");
foreach (var f in Directory.GetFiles(msnDir, "*.bar"))
    if (!missionUse.ContainsKey(Path.GetFileNameWithoutExtension(f))) missionUse[Path.GetFileNameWithoutExtension(f)] = new();
var missions = missionUse.Select(kv => new { name = kv.Key, has_file = File.Exists(Path.Combine(msnDir, kv.Key + ".bar")), used_in = kv.Value });

// Enemy levels and EXP (00battle.bin 'btlv', 'lvpm', 'enmp'): each world's battle level entries by progress flag, the
// per-level multipliers, and each enemy's record (level 0 = the world's battle level).
var battleBar = ReadBar(Path.Combine(data, "00battle.bin"));
var battle = new {
    btlv = OpenKh.Kh2.Battle.Btlv.Read(battleBar.First(e => e.Name == "btlv").Stream),
    lvpm = OpenKh.Kh2.Battle.Lvpm.Read(battleBar.First(e => e.Name == "lvpm").Stream)
        .Select((l, i) => new { level = i + 1, hp = l.HpMultiplier, strength = l.Strength, defense = l.Defense, exp = l.Experience }),
    enmp = OpenKh.Kh2.Battle.Enmp.Read(battleBar.First(e => e.Name == "enmp").Stream)
        .Select(e => new { id = e.Id, level = e.Level, hp = e.Health, exp = e.Experience, prize = e.Prize, bonus = e.BonusLevel }),
    // Attacks ('atkp', the record an attack object points at, attack+0x30): what a hit does to its target.
    atkp = OpenKh.Kh2.Battle.Atkp.Read(battleBar.First(e => e.Name == "atkp").Stream)
        .Select(a => new { sub = a.SubId, id = a.Id, type = a.Type.ToString(), power = a.Power, reaction = a.EnemyReaction,
                           effect = a.EffectOnHit, kb1 = a.KnockbackStrength1, kb2 = a.KnockbackStrength2,
                           flags = a.Flags.ToString(), kind = a.Kind.ToString(), tr = a.AttackTrReaction.ToString(),
                           combo = a.ComboGroup, interval = a.Interval }) };

var opts = new JsonSerializerOptions { WriteIndented = true, Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping };
void Save(string name, object value) => File.WriteAllText(Path.Combine(outDir, name + ".json"), JsonSerializer.Serialize(value, opts));
Save("rooms", rooms); Save("objects", objects); Save("motions", motions); Save("items", items); Save("missions", missions);
Save("callbacks", callbacks); Save("commands", cmds); Save("battle", battle); Save("stats", stats);
Console.WriteLine($"catalog: {rooms.Count} rooms, {objs.Count} objects, {motions.Count} motion sets, {item.Items.Count} items, " +
                  $"{missionUse.Count} missions -> {outDir}");
