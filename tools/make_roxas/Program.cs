// Roxas's body on Sora's skeleton (branch roxas-client-model, docs/ROXAS_BRANCH.md), built from this PC's own game
// files with OpenKH's library. Nothing from the game goes into git (build/ is ignored); the friend package ships it.
// Keeps Sora's P_EX100.mdlx (bones, part bones, shadow, collision: RL4), puts in Roxas's P_EX110 mesh groups with
// their headers (RF5) and his texture entry with the crown's slots emptied (RF12), and moves his own weights to each
// bone's twin where the two skeletons match (RF11), else to Sora's nearest weighted bone (RF6); a body bone on Roxas's
// middle whose nearest Sora bone is on one side goes to its first parent Sora has at the same place, or the first
// bone above it that his own mesh rides, instead (RL9, RF21).
// Self-check first: Sora rebuilt from his own mesh through the same code must decode back the same.
// Run from the repo root: dotnet run --project tools/make_roxas [-- <data\kh2> <out dir>]
// Writes <out>/obj/P_EX100.mdlx + Roxas's HD textures in <out>/remastered/obj/P_EX100.mdlx/, <out>_check/ with
// Sora rebuilt and his own HD set (for a no-change bench), <out>_closeup/ with Roxas's close-up under Sora's close-up
// name (step 2b, for a first look), and <out>_look/ with the look row (00objentry.bin plus the files it names, step 3
// below; Valor, Wisdom, Master and Final twins with their clothes tinted). Exit code 1 if a check fails.
using System.Numerics;
using OpenKh.Kh2;
using OpenKh.Kh2.Models;
using OpenKh.Kh2.Models.VIF;
using OpenKh.Kh2.TextureFooter;

var data = args.Length > 0 ? args[0] : @"D:\SteamLibrary\steamapps\common\KINGDOM HEARTS openkh\data\kh2";
var outDir = args.Length > 1 ? args[1] : Path.Combine("build", "mod_assets", "roxas");
var failures = 0;

// 1. Self-check: Sora through the rebuild path, his own bones (identity map).
var soraBar = ReadBar(Obj("P_EX100.mdlx"));
var check = WriteMdlx(soraBar, Rebind(ReadModel(soraBar), ReadModel(ReadBar(Obj("P_EX100.mdlx"))), i => i), null);
var soraSrc = ReadModel(ReadBar(Obj("P_EX100.mdlx")));
Console.WriteLine($"Sora: {Extras(soraSrc)}");
Verify("Sora rebuilt (self-check)", check, soraSrc, sameWeights: true);
Kept("Sora rebuilt (self-check)", check, Bytes(soraBar, Bar.EntryType.ModelTexture));
if (failures > 0) return 1;
Save(outDir + "_check", check);
CopyHd("P_EX100.mdlx", outDir + "_check");

// 2. Roxas on Sora's skeleton.
// Each Roxas bone goes to its twin (same place in the same tree shape, walked down from the shared part bones: both
// arms, RF11). shortcut: a bone without a twin goes to the nearest weighted Sora bone by rest place; those over 3
// units away (RF6, hair, collar, hip pieces) may bend oddly. Middle stays middle: a body bone on Roxas's middle whose
// nearest Sora bone is on one side (the crotch and seat took Sora's small hanging pieces, RL9, RF18) goes up its
// parents to the first one Sora has (same place, parent at the same place), as Roxas's own rig hangs it, then up
// Sora's parents to the first one his own mesh rides (his bone 3, where the legs hang, carries none: RF21). The head is
// left out: the hair looks right. Bones on one side riding those pieces (18, 33, 224, 226) stay until a look says.
soraBar = ReadBar(Obj("P_EX100.mdlx")); // fresh: the self-check's write replaced its model entry
var sora = ReadModel(soraBar);
var roxBar = ReadBar(Obj("P_EX110.mdlx"));
var rox = ReadModel(roxBar);
var map = BodyMap(sora, rox);
if (failures > 0) return 1;
var crown = ModelTexture.Read(new MemoryStream(Bytes(soraBar, Bar.EntryType.ModelTexture))).TextureFooterData.TextureAnimationList[2];
Check(crown.BaseSlotIndex == 0x9A && crown.MaximumSlotIndex == 0xA4, "Sora's third face block isn't the crown (F121, F122)");
var roxTexture = NoSlots(Bytes(roxBar, Bar.EntryType.ModelTexture), crown.BaseSlotIndex, crown.MaximumSlotIndex);
if (failures > 0) return 1;
var roxFile = WriteMdlx(soraBar, Rebind(sora, rox, i => map[i]), new MemoryStream(roxTexture));
var roxSrc = ReadModel(ReadBar(Obj("P_EX110.mdlx")));
Console.WriteLine($"Roxas: {Extras(roxSrc)}");
Verify("Roxas on Sora's skeleton", roxFile, roxSrc, sameWeights: false); // rest places and packing only, not the weights
Kept("Roxas on Sora's skeleton", roxFile, roxTexture);
if (failures > 0) return 1;
Save(outDir, roxFile);
CopyHd("P_EX110.mdlx", outDir); // Roxas's textures and face blocks are all kept, so his HD set fits under Sora's name (RL5)

// 2b. Roxas's close-up (H_EX510) on Sora's (H_EX500). Both repeat their field skeleton's first bones (RF43), so the body
// takes step 2's rules on the close-up pair. Their faces move by bones, not texture animation (RF45): each head bone
// goes to the Sora head bone in the same part (the jaw and what hangs on it, the rest of the face, the hair) whose
// carried vertices' centre sits nearest to its own, so his chin (Sora has none) rides the jaw and his teeth Sora's.
// Self-check first, as in step 1. Writes <out>_closeup/ with it under Sora's close-up name, for a first look.
var hSoraBar = ReadBar(Obj("H_EX500.mdlx"));
var hCheck = WriteMdlx(hSoraBar, Rebind(ReadModel(hSoraBar), ReadModel(ReadBar(Obj("H_EX500.mdlx"))), i => i), null);
var hSoraSrc = ReadModel(ReadBar(Obj("H_EX500.mdlx")));
Console.WriteLine($"Sora's close-up: {Extras(hSoraSrc)}");
Verify("Sora's close-up rebuilt (self-check)", hCheck, hSoraSrc, sameWeights: true);
Kept("Sora's close-up rebuilt (self-check)", hCheck, Bytes(hSoraBar, Bar.EntryType.ModelTexture), "H_EX500.mdlx");
if (failures > 0) return 1;
hSoraBar = ReadBar(Obj("H_EX500.mdlx"));
var hSora = ReadModel(hSoraBar);
var hRoxBar = ReadBar(Obj("H_EX510.mdlx"));
var hRox = ReadModel(hRoxBar);
var hMap = BodyMap(hSora, hRox);
if (failures > 0) return 1;
FaceMap(hSora, hRox, hMap, (130, 142), (132, 158));
if (failures > 0) return 1;
var hTexture = Bytes(hRoxBar, Bar.EntryType.ModelTexture);
var hFile = WriteMdlx(hSoraBar, Rebind(hSora, hRox, i => hMap[i]), new MemoryStream(hTexture));
var hRoxSrc = ReadModel(ReadBar(Obj("H_EX510.mdlx")));
Console.WriteLine($"Roxas's close-up: {Extras(hRoxSrc)}");
Verify("Roxas's close-up on Sora's", hFile, hRoxSrc, sameWeights: false);
Kept("Roxas's close-up on Sora's", hFile, hTexture, "H_EX500.mdlx");
if (failures > 0) return 1;
Save(outDir + "_closeup", hFile, "H_EX500.mdlx");
CopyHd("H_EX510.mdlx", outDir + "_closeup", "H_EX500.mdlx");

// 3. The look row: Sora's row with its own model name, as his world costumes have (RF25), so the copy can wear Roxas
// while every Sora stays Sora. Its id sits far above the game's highest (other mods add theirs right after it) and
// clear of the ids the lookup swaps for a party member's (RL10). shortcut: a loose whole table, for the bench only;
// shipping needs a mod.yml objentry patch, since a whole table would wipe other mods' rows.
// Each Sora body (base, Drive Forms 1-6 as the game's form record lists them) and its Roxas twin row: the body's row
// with its own model name, so the twin keeps that body's motions and its effects file (a row's .a.us and HD sets go by
// its model name, RF25; every body has its own .a.us, RF29). Ids fixed here: new pairs get new ids, old ones never move.
(uint Sora, uint Twin)[] pairs = { (0x54, 0x5A5A), (0x55, 0x5A5B), (0x56, 0x5A5C), (0x57, 0x5A5D), (0x58, 0x5A5E),
                                   (0x59, 0x5A5F), (0x95D, 0x5A60) };
// Sora's close-ups (base, Valor, Wisdom, Master, Final, Limit: RF46) and their twins: each twin's file is Roxas's
// close-up from step 2b (Valor's, Wisdom's, Master's and Final's HD clothes then tinted below); close-up rows load
// no .a. file.
(uint Sora, uint Twin)[] closeups = { (0x108, 0x5A61), (0xC8, 0x5A62), (0x5F9, 0x5A63), (0x5FA, 0x5A64), (0x5FB, 0x5A65),
                                      (0x97F, 0x5A66) };
var all = pairs.Concat(closeups).ToArray();
var gameTable = File.ReadAllBytes(Path.Combine(data, "00objentry.bin"));
var rows = Objentry.Read(new MemoryStream(gameTable));
var rowsEnd = 8 + rows.Count * 0x60;
var tail = gameTable[rowsEnd..]; // the game's file pads the table to 16 bytes with 0xCD
byte[] Table(IEnumerable<Objentry> r) { var t = new MemoryStream(); Objentry.Write(t, r); t.Write(tail); return t.ToArray(); }
Check(Table(rows).SequenceEqual(gameTable), "the object table doesn't write back byte for byte");
Objentry Fresh(uint id) => Objentry.Read(new MemoryStream(gameTable)).Single(r => r.ObjectId == id);
var twinName = new Dictionary<uint, string>();
var twinRows = new List<Objentry>();
foreach (var (soraId, twinId) in all)
{
    Check(rows.Count(r => r.ObjectId == soraId) == 1 && rows.All(r => r.ObjectId != twinId) && twinId < 0x10000000
          && (twinId < 0x236 || twinId > 0x3EE) && twinId != 0x62A && twinId != 0x62B, $"object id {twinId:X} taken or swapped by the lookup");
    var t = Fresh(soraId);
    twinName[soraId] = t.ModelName + "_RX";
    t.ObjectId = twinId;
    t.ModelName = twinName[soraId];
    twinRows.Add(t);
}
if (failures > 0) return 1;
var lookTable = Table(rows.Concat(twinRows).OrderBy(r => r.ObjectId));
// Raw rows by id; the new table must be the game's rows, byte for byte, plus one row per pair.
Dictionary<uint, byte[]> RawRows(byte[] t) => Enumerable.Range(0, BitConverter.ToInt32(t, 4))
    .Select(i => t.AsSpan(8 + i * 0x60, 0x60).ToArray()).ToDictionary(r => BitConverter.ToUInt32(r, 0));
var (gameRaw, lookRaw) = (RawRows(gameTable), RawRows(lookTable));
Check(lookRaw.Count == gameRaw.Count + all.Length && lookTable.Length == gameTable.Length + 0x60 * all.Length
      && lookTable.AsSpan(lookTable.Length - tail.Length).SequenceEqual(tail)
      && gameRaw.All(g => lookRaw.TryGetValue(g.Key, out var l) && l.SequenceEqual(g.Value)), "the look table changed more than the new rows");
bool OnlyName(byte[] a, byte[] b, bool id) => Enumerable.Range(0, 0x60).All(i => (id && i < 4) || (i >= 8 && i < 0x28) || a[i] == b[i]);
string Name(byte[] r) => System.Text.Encoding.ASCII.GetString(r, 8, 0x20).TrimEnd('\0');
foreach (var (soraId, twinId) in all)
    Check(OnlyName(lookRaw[twinId], gameRaw[soraId], true) && Name(lookRaw[twinId]) == twinName[soraId]
          && Objentry.Read(new MemoryStream(lookTable)).Single(r => r.ObjectId == twinId) is var back
          && back.NoApdx == Fresh(soraId).NoApdx && back.AnimationName == Fresh(soraId).AnimationName,
        $"twin {twinId:X} differs from Sora's row {soraId:X} beyond its id and model name, or lost its motions or effects");
// The client's table, for the bench only: each pair's model names swapped, so the game itself loads Roxas for the
// player's every body and a copy wearing the twin rows shows Sora (in the real feature the DLL swaps them at runtime).
var clientRows = Objentry.Read(new MemoryStream(lookTable));
foreach (var (soraId, twinId) in all)
{
    var (a, b) = (clientRows.Single(r => r.ObjectId == soraId), clientRows.Single(r => r.ObjectId == twinId));
    (a.ModelName, b.ModelName) = (b.ModelName, a.ModelName);
}
var clientTable = Table(clientRows);
var clientRaw = RawRows(clientTable);
Check(clientTable.Length == lookTable.Length && lookRaw.All(l => OnlyName(l.Value, clientRaw[l.Key], false))
      && all.All(p => Name(clientRaw[p.Sora]) == twinName[p.Sora] && Name(clientRaw[p.Twin]) == Name(gameRaw[p.Sora]))
      && lookRaw.Keys.Except(all.SelectMany(p => new[] { p.Sora, p.Twin })).All(k => clientRaw[k].SequenceEqual(lookRaw[k])),
    "the client table differs from the look table beyond the pairs' model names");
if (failures > 0) return 1;
var lookDir = outDir + "_look";
Directory.CreateDirectory(Path.Combine(lookDir, "obj"));
Directory.CreateDirectory(Path.Combine(lookDir, "client"));
File.WriteAllBytes(Path.Combine(lookDir, "00objentry.bin"), lookTable);
File.WriteAllBytes(Path.Combine(lookDir, "client", "00objentry.bin"), clientTable);
// The HUD portrait is the "face" pair in the body's .a.us (BAR types 0x18 picture, 0x19 its layout; each Sora body has
// its own): every twin takes the prologue Roxas's from P_EX110.a.us (your ask 2026-12-19). Same sizes, so it's a byte
// patch; the face's HD texture is the folder's last one (1024x512), swapped for P_EX110.a.us's only one.
var roxAus = File.ReadAllBytes(Obj("P_EX110.a.us"));
var roxFaceHd = Path.Combine(data, "remastered", "obj", "P_EX110.a.us", "-0.dds");
Check(Directory.GetFiles(Path.GetDirectoryName(roxFaceHd)!).Length == 1 && Dds(roxFaceHd) == (1024, 512), "the prologue Roxas's face HD isn't one 1024x512 texture");
foreach (var (soraId, _) in pairs)
{
    var (body, twin) = (Name(gameRaw[soraId]), twinName[soraId]);
    File.WriteAllBytes(Path.Combine(lookDir, "obj", twin + ".mdlx"), roxFile);
    var aus = File.ReadAllBytes(Obj(body + ".a.us"));
    File.WriteAllBytes(Path.Combine(lookDir, "obj", twin + ".a.us"), WithFace(aus, roxAus, body));
    CopyHd("P_EX110.mdlx", lookDir, twin + ".mdlx");
    CopyHd(body + ".a.us", lookDir, twin + ".a.us");
    var hd = Directory.GetFiles(Path.Combine(lookDir, "remastered", "obj", twin + ".a.us")).OrderBy(f => int.Parse(Path.GetFileNameWithoutExtension(f)[1..])).ToList();
    Check(Dds(hd[^1]) == (1024, 512) && hd.Count(f => Dds(f) == (1024, 512)) == 1, $"{body}.a.us: its face HD isn't the one last 1024x512 texture");
    File.Copy(roxFaceHd, hd[^1], true);
}
if (failures > 0) return 1;
foreach (var (soraId, _) in closeups) // the base close-up's build fits each form's: same bones, shadow and collision
{
    var twin = twinName[soraId];
    Kept(twin, hFile, hTexture, Name(gameRaw[soraId]) + ".mdlx");
    File.WriteAllBytes(Path.Combine(lookDir, "obj", twin + ".mdlx"), hFile);
    CopyHd("H_EX510.mdlx", lookDir, twin + ".mdlx");
}
if (failures > 0) return 1;
// Drive Form colours (your picks 2026-12-19: the medium set, Master's yellow a bit stronger; Limit and Anti stay plain):
// each form twin's clothes texture (P_EX110's texture 0, H_EX510's 1: RF50) tinted in its HD copy, the one the PC game
// draws (RF51). OKLCH hue in degrees, chroma, lightness scale. shortcut: the 256-colour texture inside the model stays
// plain (a game without the HD textures would show plain clothes); tint its palette too if that's ever needed.
var tints = new Dictionary<string, (double Hue, double Chroma, double Light)>
{
    ["BTLF"] = (27, 0.13, 0.72), ["MAGF"] = (258, 0.11, 0.78), ["TRIF"] = (86, 0.15, 0.93), ["ULTF"] = (250, 0.016, 1.10),
};
foreach (var (soraId, _) in all)
    if (tints.TryGetValue(Name(gameRaw[soraId]).Split('_')[^1], out var tint))
    {
        var (src, clothes) = closeups.Any(p => p.Sora == soraId) ? ("H_EX510.mdlx", 1) : ("P_EX110.mdlx", 0);
        TintClothes(src, clothes, Path.Combine(lookDir, "remastered", "obj", twinName[soraId] + ".mdlx"), tint);
    }
if (failures > 0) return 1;
File.WriteAllLines(Path.Combine(lookDir, "twins.txt"), all.Select(p => $"{p.Sora:X} {p.Twin:X} {Name(gameRaw[p.Sora])} {twinName[p.Sora]}"));
Console.WriteLine($"{pairs.Length} body twin rows (Roxas with each body's motions and effects) and {closeups.Length} close-up " +
                  $"twin rows in a table of {lookRaw.Count} rows, " +
                  $"and the client's swapped table; wrote {lookDir}");
return 0;

string Obj(string name) => Path.Combine(data, "obj", name);

// A BAR's entries from its header: (type, offset, size); 16-byte header, then 16 bytes an entry (type u16 at +0, offset +8, size +12).
List<(int Type, int Offset, int Size)> BarEntries(byte[] b) => Enumerable.Range(0, BitConverter.ToInt32(b, 4))
    .Select(i => ((int)BitConverter.ToUInt16(b, 16 + i * 16), BitConverter.ToInt32(b, 24 + i * 16), BitConverter.ToInt32(b, 28 + i * 16))).ToList();

// aus with its face pair (types 0x18, 0x19) replaced by from's, byte for byte in place; nothing else may change.
byte[] WithFace(byte[] aus, byte[] from, string name)
{
    var output = (byte[])aus.Clone();
    var (mine, theirs) = (BarEntries(aus).Where(e => e.Type is 0x18 or 0x19).ToList(), BarEntries(from).Where(e => e.Type is 0x18 or 0x19).ToList());
    Check(mine.Count == 2 && theirs.Count == 2 && mine.Zip(theirs).All(p => p.First.Type == p.Second.Type && p.First.Size == p.Second.Size),
        $"{name}.a.us: its face pair doesn't match the prologue Roxas's in types and sizes");
    if (mine.Count != 2 || theirs.Count != 2) return output;
    foreach (var (m, t) in mine.Zip(theirs)) Array.Copy(from, t.Offset, output, m.Offset, Math.Min(m.Size, t.Size));
    bool InFace(int i) => mine.Any(e => i >= e.Offset && i < e.Offset + e.Size);
    Check(output.Length == aus.Length && Enumerable.Range(0, aus.Length).All(i => InFace(i) || output[i] == aus[i])
          && mine.Zip(theirs).All(p => output.AsSpan(p.First.Offset, p.First.Size).SequenceEqual(from.AsSpan(p.Second.Offset, p.Second.Size))),
        $"{name}.a.us: the face patch changed more than the face");
    return output;
}

(int, int) Dds(string path) { var h = File.ReadAllBytes(path)[..20]; return (BitConverter.ToInt32(h, 16), BitConverter.ToInt32(h, 12)); }
Bar ReadBar(string path) => Bar.Read(new MemoryStream(File.ReadAllBytes(path)));
Bar.Entry Entry(Bar bar, Bar.EntryType type) => bar.First(e => e.Type == type);
ModelSkeletal ReadModel(Bar bar) => ModelSkeletal.Read(Entry(bar, Bar.EntryType.Model).Stream);
HashSet<int> Weighted(ModelSkeletal m) =>
    m.Groups.SelectMany(g => g.Mesh.Vertices).SelectMany(v => v.BPositions).Select(b => b.BoneIndex).ToHashSet();

// Roxas bone -> Sora bone at the same rest place, walked down both trees in step from each shared part bone; below a
// bone whose children differ in number, or a child whose subtree size differs, nothing is paired.
Dictionary<int, int> Twins(ModelSkeletal r, ModelSkeletal s, Matrix4x4[] rMat, Matrix4x4[] sMat)
{
    var twins = new Dictionary<int, int>();
    void Walk(int a, int b)
    {
        if (Vector3.Distance(rMat[a].Translation, sMat[b].Translation) > 0.01f) return;
        if (twins.TryGetValue(a, out var had)) { Check(had == b, $"bone {a} has two twins, {had} and {b}"); return; }
        twins[a] = b;
        var (ka, kb) = (Kids(r, a), Kids(s, b));
        if (ka.Count != kb.Count) return;
        for (var i = 0; i < ka.Count; i++)
            if (Under(r, ka[i]).Count == Under(s, kb[i]).Count) Walk(ka[i], kb[i]);
    }
    for (var k = 0; k < r.BoneData.BoneReferences.Length; k++)
        if (r.BoneData.BoneReferences[k] >= 0 && s.BoneData.BoneReferences[k] >= 0)
            Walk(r.BoneData.BoneReferences[k], s.BoneData.BoneReferences[k]);
    return twins;
}

// Step 2b's head rule, on top of BodyMap: each weighted head bone of Roxas's goes to the weighted Sora head bone in the
// same part (under the jaw; the rest of the face; the hair and the head itself) whose carried vertices' weighted centre
// sits nearest to its own, a Sora bone resting at its very place first; one resting at the head's own place (the eyelid
// roots, whose pieces sit behind the eyes) rides the head. The face and jaw must come out mirrored: a bone's mirror goes
// to its target's mirror. face and jaw: each model's face root (at the head's place) and jaw bone (same place in both).
void FaceMap(ModelSkeletal sora, ModelSkeletal rox, Dictionary<int, int> map, (int Rox, int Sora) face, (int Rox, int Sora) jaw)
{
    int headR = rox.BoneData.BoneReferences[0], headS = sora.BoneData.BoneReferences[0];
    var (rm, sm) = (ModelCommon.GetBoneMatrices(rox.Bones), ModelCommon.GetBoneMatrices(sora.Bones));
    bool At(Matrix4x4 a, Matrix4x4 b) => Vector3.Distance(a.Translation, b.Translation) < 0.01f;
    Check(At(rm[headR], sm[headS]) && At(rm[face.Rox], rm[headR]) && At(sm[face.Sora], sm[headS]) && At(rm[jaw.Rox], sm[jaw.Sora])
          && Under(rox, headR).Contains(face.Rox) && Under(rox, face.Rox).Contains(jaw.Rox)
          && Under(sora, headS).Contains(face.Sora) && Under(sora, face.Sora).Contains(jaw.Sora),
        "the close-ups' head, face root and jaw aren't where RF45 has them");
    if (failures > 0) return;
    int Part(ModelSkeletal m, int b, int f, int j) => Under(m, j).Contains(b) ? 2 : Under(m, f).Contains(b) ? 1 : 0;
    var (cr, cs) = (Carried(rox), Carried(sora));
    var soraHead = Under(sora, headS).Where(cs.ContainsKey).ToList();
    var parts = new[] { "hair and head", "face", "jaw" };
    var lines = new List<string>[3] { new(), new(), new() };
    foreach (var r in Under(rox, headR).Where(map.ContainsKey).Order())
    {
        var part = Part(rox, r, face.Rox, jaw.Rox);
        var same = soraHead.Where(s => Part(sora, s, face.Sora, jaw.Sora) == part).ToList();
        if (same.Any(s => At(sm[s], rm[r]))) same = same.Where(s => At(sm[s], rm[r])).ToList();
        map[r] = At(rm[r], rm[headR]) ? headS : same.MinBy(s => Vector3.Distance(cr[r], cs[s]));
        Check(map[r] == headS || Part(sora, map[r], face.Sora, jaw.Sora) == part, $"head bone {r} left its part");
        lines[part].Add($"{r}->{map[r]}({Vector3.Distance(cr[r], cs[map[r]]):0.0})");
    }
    for (var i = 0; i < 3; i++) Console.WriteLine($"close-up {parts[i]}: {string.Join(" ", lines[i])}");
    int Depth(ModelSkeletal m, int b) => b < 0 ? 0 : 1 + Depth(m, m.Bones[b].ParentIndex);
    // the bone resting at b's place mirrored left to right, as deep in the tree (a parent and child can rest at one place), or -1
    int Mirror(ModelSkeletal m, Matrix4x4[] mats, IEnumerable<int> bones, int b)
    {
        var at = mats[b].Translation * new Vector3(-1, 1, 1);
        var found = bones.Where(x => Vector3.Distance(mats[x].Translation, at) < 0.05f && Depth(m, x) == Depth(m, b)).ToList();
        return found.Count == 1 ? found[0] : -1;
    }
    var mirrored = 0;
    foreach (var r in Under(rox, face.Rox).Where(map.ContainsKey).Where(r => map[r] != headS))
    {
        var mr = Mirror(rox, rm, Under(rox, face.Rox).Where(map.ContainsKey), r);
        if (mr < 0 || mr == r) continue;
        mirrored++;
        Check(map[mr] == Mirror(sora, sm, soraHead, map[r]), $"face bone {r}->{map[r]}, but its mirror {mr}->{map[mr]}");
    }
    Console.WriteLine($"{mirrored} face bones with a mirror, each mapped to its target's mirror");
    Console.WriteLine("Sora head bones none of Roxas's ride (their moves go unused): " +
                      string.Join(" ", soraHead.Except(map.Values).Order()));
}

// Each weighted bone's carried vertices: their weighted centre at rest.
Dictionary<int, Vector3> Carried(ModelSkeletal m)
{
    var sum = new Dictionary<int, (Vector3 P, float W)>();
    foreach (var v in m.Groups.SelectMany(g => g.Mesh.Vertices))
        foreach (var b in v.BPositions)
        {
            var (p, w) = sum.GetValueOrDefault(b.BoneIndex);
            sum[b.BoneIndex] = (p + v.Position * b.Position.W, w + b.Position.W);
        }
    return sum.ToDictionary(e => e.Key, e => e.Value.P / e.Value.W);
}

// Roxas bone -> Sora bone for one skeleton pair, by step 2's rules (the close-up's body takes them too: RF43).
Dictionary<int, int> BodyMap(ModelSkeletal sora, ModelSkeletal rox)
{
    var rm = ModelCommon.GetBoneMatrices(rox.Bones);
    var sm = ModelCommon.GetBoneMatrices(sora.Bones);
    var soraWeighted = Weighted(sora).Order().ToList();
    int Skinned(int s) { while (s >= 0 && !soraWeighted.Contains(s)) s = sora.Bones[s].ParentIndex; return s; }
    int Nearest(int r) => soraWeighted.MinBy(s => Vector3.Distance(rm[r].Translation, sm[s].Translation));
    var twins = Twins(rox, sora, rm, sm);
    foreach (var side in new[] { 16, 17 }) // the left and right collar: every bone of both arms has its twin (RF11)
    {
        var arm = Under(rox, rox.BoneData.BoneReferences[side]);
        Check(arm.All(twins.ContainsKey), $"arm {side}: {arm.Count(b => !twins.ContainsKey(b))} of {arm.Count} bones without a twin");
    }
    foreach (var (r, s) in twins) // a twin's parent is the parent's twin
        if (twins.TryGetValue(rox.Bones[r].ParentIndex, out var tp)) Check(sora.Bones[s].ParentIndex == tp, $"twin {r}->{s}: parents differ");
    if (failures > 0) return new();
    var map = Weighted(rox).ToDictionary(r => r, r => twins.TryGetValue(r, out var t) ? t : Nearest(r));
    var head = Under(rox, rox.BoneData.BoneReferences[0]);
    bool Middle(float x) => MathF.Abs(x) < 0.5f;
    bool Body(int r) => !twins.ContainsKey(r) && !head.Contains(r) && Middle(rm[r].Translation.X);
    var pinned = map.Keys.Where(r => Body(r) && !Middle(sm[map[r]].Translation.X)).Order().ToList();
    foreach (var r in pinned)
    {
        var a = (int)rox.Bones[r].ParentIndex;
        while (a >= 0 && Same(a) < 0) a = rox.Bones[a].ParentIndex;
        Check(a >= 0, $"bone {r}: no parent Sora has at the same place");
        if (a >= 0) map[r] = Skinned(Same(a));
    }
    Console.WriteLine($"{pinned.Count} middle bones on a one-sided Sora bone, moved to their first parent Sora has and skins: " +
                      string.Join(", ", pinned.Select(r => $"{r}->{map[r]}")));
    foreach (var r in map.Keys.Where(Body)) Check(Middle(sm[map[r]].Translation.X), $"middle bone {r} still on Sora's one-sided bone {map[r]}");
    // Roxas's pieces under the pelvis (the Sora bone both thighs hang from) with no twin and all their vertices below the
    // hip joints ride the first bone above the pelvis that Sora's own mesh rides, alone, one bone per vertex as his whole
    // mesh does (RL9, RF21; your pick 2026-12-19). The waistband pieces above the hip joints (18, 33) keep their map.
    int femurL = sora.BoneData.BoneReferences[32], femurR = sora.BoneData.BoneReferences[33];
    var pelvis = Enumerable.Range(0, sora.Bones.Count)
        .Single(s => Kids(sora, s).Count(k => Under(sora, k).Contains(femurL) || Under(sora, k).Contains(femurR)) == 2);
    var hips = Skinned(pelvis);
    int Matched(int r) { var a = (int)rox.Bones[r].ParentIndex; while (a >= 0 && Same(a) < 0) a = rox.Bones[a].ParentIndex; return a < 0 ? -1 : Same(a); }
    var roxVerts = rox.Groups.SelectMany(g => g.Mesh.Vertices).ToList();
    var family = map.Keys.Where(r => !twins.ContainsKey(r) && Matched(r) == pelvis
        && roxVerts.Where(v => v.BPositions.Any(b => b.BoneIndex == r)).All(v => v.Position.Y < sm[femurL].Translation.Y)).Order().ToArray();
    foreach (var r in family) map[r] = hips;
    Console.WriteLine($"pieces under the pelvis {pelvis}: {string.Join(", ", family)}, all on {hips}");
    foreach (var (r, s) in map) // every weight lands on a bone Sora's own mesh rides (RF21)
        Check(soraWeighted.Contains(s), $"Roxas bone {r} goes to Sora bone {s}, which none of his own vertices ride");
    if (failures > 0) return new();
    var moved = map.Where(p => p.Value != Nearest(p.Key)).OrderBy(p => p.Key).ToList();
    Console.WriteLine($"{twins.Count} twins; {moved.Count} weighted bones moved from the nearest rule: " +
                      string.Join(", ", moved.Select(p => $"{p.Key}: {Nearest(p.Key)}->{p.Value}")));
    var far = map.Where(p => Vector3.Distance(rm[p.Key].Translation, sm[p.Value].Translation) > 3).OrderBy(p => p.Key).ToList();
    Console.WriteLine($"{map.Count} Roxas bones -> {map.Values.Distinct().Count()} Sora bones; {far.Count} over 3 units: " +
                      string.Join(", ", far.Select(p => $"{p.Key}->{p.Value}")));
    var ties = map.Keys.Where(r => !twins.ContainsKey(r) && !pinned.Contains(r)).Where(r =>
    {
        var d = soraWeighted.Select(s => Vector3.Distance(rm[r].Translation, sm[s].Translation)).Order().Take(2).ToArray();
        return d[1] - d[0] < 0.01f;
    }).Order().ToList();
    Console.WriteLine($"{ties.Count} ties (two Sora bones as near, lowest index taken): " + string.Join(", ", ties.Select(r => $"{r}->{map[r]}")));
    return map;

    // Roxas bone a's twin, or the one Sora bone at its place whose parent sits where a's parent does; -1 if none.
    int Same(int a)
    {
        if (twins.TryGetValue(a, out var t)) return t;
        bool At(int x, int y) => x < 0 || y < 0 ? x == y : Vector3.Distance(rm[x].Translation, sm[y].Translation) < 0.01f;
        var found = Enumerable.Range(0, sora.Bones.Count).Where(s => At(a, s) && At(rox.Bones[a].ParentIndex, sora.Bones[s].ParentIndex)).ToList();
        return found.Count == 1 ? found[0] : -1;
    }
}

List<int> Kids(ModelSkeletal m, int b) => Enumerable.Range(0, m.Bones.Count).Where(i => m.Bones[i].ParentIndex == b).ToList();
HashSet<int> Under(ModelSkeletal m, int top) => Kids(m, top).SelectMany(k => Under(m, k)).Append(top).ToHashSet();

// The texture entry with the face blocks' slot table entries for slots lo..hi emptied (byte patch, nothing else moves).
// Each TEXA tag: +0x10 base slot, +0x12 max slot, +0x20 slot table offset from tag+8, u16 entries (raw-texture.md).
byte[] NoSlots(byte[] tex, int lo, int hi)
{
    var blocks = ModelTexture.Read(new MemoryStream(tex)).TextureFooterData.TextureAnimationList;
    var tags = Enumerable.Range(0, tex.Length - 0x30).Where(o => tex[o] == 'T' && tex[o + 1] == 'E' && tex[o + 2] == 'X' && tex[o + 3] == 'A'
        && blocks.Any(a => BitConverter.ToUInt16(tex, o + 10) == a.TextureIndex && BitConverter.ToUInt16(tex, o + 0x10) == a.BaseSlotIndex
                           && BitConverter.ToUInt16(tex, o + 0x12) == a.MaximumSlotIndex)).ToList();
    Check(tags.Count == blocks.Count, $"{tags.Count} face block tags found, want {blocks.Count}");
    var output = (byte[])tex.Clone();
    var emptied = new List<string>();
    foreach (var o in tags)
    {
        int lowest = BitConverter.ToUInt16(tex, o + 0x10), highest = BitConverter.ToUInt16(tex, o + 0x12);
        var table = o + 8 + BitConverter.ToInt32(tex, o + 0x20);
        for (var slot = Math.Max(lo, lowest); slot <= Math.Min(hi, highest); slot++)
        {
            var at = table + 2 * (slot - lowest);
            if (BitConverter.ToUInt16(output, at) == 0) continue;
            emptied.Add($"block {tags.IndexOf(o)} slot {slot}: animation {BitConverter.ToUInt16(output, at) - 1}");
            output[at] = output[at + 1] = 0;
        }
    }
    var after = ModelTexture.Read(new MemoryStream(output)).TextureFooterData.TextureAnimationList; // only those entries changed
    for (var i = 0; i < blocks.Count; i++)
        for (var j = 0; j < blocks[i].SlotTable.Length; j++)
        {
            var slot = blocks[i].BaseSlotIndex + j;
            Check(after[i].SlotTable[j] == (slot >= lo && slot <= hi ? 0 : blocks[i].SlotTable[j]), $"block {i} slot {slot}: wrong after the patch");
        }
    Check(tex.Zip(output).Count(p => p.First != p.Second) <= 2 * emptied.Count, "the patch changed more than the slot entries");
    Console.WriteLine($"crown slots {lo}-{hi} emptied on Roxas's face: " + (emptied.Count > 0 ? string.Join(", ", emptied) : "none were set"));
    return output;
}

// A mesh vertex at its rest place, weighted to Sora's bones (weights merged where two bones map to one).
VifCommon.VifVertex Corner(ModelCommon.UVBVertex v, Matrix4x4[] bones, Func<int, int> toSora)
{
    var c = new VifCommon.VifVertex
    {
        AbsolutePosition = v.Position, UvCoord = new VifCommon.UVCoord((short)v.U, (short)v.V), Color = v.Color, Normal = v.Normal
    };
    foreach (var w in v.BPositions.GroupBy(b => toSora(b.BoneIndex), b => b.Position.W))
        c.RelativePositions.Add(new VifCommon.BoneRelativePosition
        {
            BoneIndex = w.Key, Weight = w.Sum(), Coord = ModelCommon.getRelativePosition(v.Position, bones[w.Key], w.Sum())
        });
    return c;
}

List<DmaVifPacket> Pack(VifMesh mesh)
{
    // OpenKH issue #1300: the packer can throw on many multi-weight vertices; a lower MEMORY_LIMIT avoids it.
    for (var limit = 0xE0; ; limit -= 0x10)
    {
        VifProcessor.MEMORY_LIMIT = limit;
        try { return VifProcessor.vifMeshToDmaVifPackets(mesh); }
        catch (Exception e) when (limit > 0x40 && e.Message.Contains("size exceeded"))
        {
            Console.WriteLine($"  packer retry below 0x{limit:X}");
        }
    }
}

// Sora's model with src's mesh groups, as OpenKH's importer builds one (MdlxEditorImporter.replaceMeshModelSkeletal).
ModelSkeletal Rebind(ModelSkeletal soraModel, ModelSkeletal src, Func<int, int> toSora)
{
    var bones = ModelCommon.GetBoneMatrices(soraModel.Bones);
    var model = new ModelSkeletal
    {
        ModelHeader = soraModel.ModelHeader, TextureCount = src.TextureCount, Bones = soraModel.Bones,
        BoneData = soraModel.BoneData, Shadow = soraModel.Shadow, Groups = new()
    };
    var address = VifUtils.calcBaseAddress(soraModel.Bones.Count, src.Groups.Count);
    VifProcessor.LoadOptions(src.Groups.Select(g =>
    {
        bool colors = g.Mesh.Vertices.All(v => v.Color != null), normals = g.Mesh.Vertices.All(v => v.Normal != null);
        return new VifProcessor.MeshOptions(colors, colors, normals, normals);
    }).ToList());
    foreach (var g in src.Groups)
    {
        var mesh = new VifMesh();
        foreach (var t in g.Mesh.Triangles) // one vertex object per corner: VifFace writes its draw flag into the vertex
            mesh.Faces.Add(new VifCommon.VifFace(Corner(g.Mesh.Vertices[t[0]], bones, toSora),
                Corner(g.Mesh.Vertices[t[1]], bones, toSora), Corner(g.Mesh.Vertices[t[2]], bones, toSora)));
        var group = VifProcessor.getSkeletalGroup(Pack(mesh), 0, address);
        group.Header.AttributesBitfield = g.Header.AttributesBitfield; // the packer leaves these zero (RL2)
        group.Header.TextureIndex = g.Header.TextureIndex;
        group.Header.Alternative = g.Header.Alternative;
        model.Groups.Add(group);
        address += VifProcessor.getGroupSize(group);
        VifProcessor.NextMeshOptions();
    }
    return model;
}

// Sora's file with the new model entry (and texture entry, if given); his collision stays.
byte[] WriteMdlx(Bar bar, ModelSkeletal model, Stream texture)
{
    var modelEntry = Entry(bar, Bar.EntryType.Model);
    var head = new byte[0x90]; // the reserved bytes before the model header, kept as they were
    modelEntry.Stream.Position = 0;
    modelEntry.Stream.ReadExactly(head);
    var ms = new MemoryStream();
    ms.Write(head);
    model.Write(ms);
    modelEntry.Stream = ms;
    if (texture != null) Entry(bar, Bar.EntryType.ModelTexture).Stream = texture;
    foreach (var e in bar) e.Stream.Position = 0;
    var file = new MemoryStream();
    Bar.Write(file, bar);
    return file.ToArray();
}

// Reads the written file back and compares every triangle's corners with the source's: rest place, UVs, and (for the
// self-check) the weights. Every vertex must weigh 1 in all and point at a real bone.
void Verify(string name, byte[] file, ModelSkeletal src, bool sameWeights)
{
    var back = ReadModel(Bar.Read(new MemoryStream(file)));
    Check(back.Groups.Count == src.Groups.Count, $"{name}: {back.Groups.Count} groups, want {src.Groups.Count}");
    for (var gi = 0; gi < Math.Min(back.Groups.Count, src.Groups.Count); gi++)
    {
        var a = src.Groups[gi];
        var b = back.Groups[gi];
        Check(a.Header.AttributesBitfield == b.Header.AttributesBitfield && a.Header.TextureIndex == b.Header.TextureIndex,
            $"{name} group {gi}: header bits");
        Check(a.Mesh.Triangles.Count == b.Mesh.Triangles.Count,
            $"{name} group {gi}: {b.Mesh.Triangles.Count} triangles, want {a.Mesh.Triangles.Count}");
        for (var k = 0; k < Math.Min(a.Mesh.Triangles.Count, b.Mesh.Triangles.Count); k++)
        {
            var (ta, tb) = (a.Mesh.Triangles[k], b.Mesh.Triangles[k]); // same corners in the same turning order (winding)
            Check(Enumerable.Range(0, 3).Any(r => Enumerable.Range(0, 3).All(j =>
                    SameCorner(a.Mesh.Vertices[ta[j]], b.Mesh.Vertices[tb[(j + r) % 3]], sameWeights))),
                $"{name} group {gi} triangle {k}: corners or winding differ");
        }
        foreach (var v in b.Mesh.Vertices)
            Check(v.BPositions.All(p => p.BoneIndex >= 0 && p.BoneIndex < back.Bones.Count)
                  && MathF.Abs(v.BPositions.Sum(p => p.Position.W) - 1) < 0.01f, $"{name} group {gi}: a vertex's weights are off");
    }
    Console.WriteLine($"{name}: {back.Groups.Count} groups, {back.Groups.Sum(g => g.Mesh.Triangles.Count)} triangles, " +
                      $"{file.Length} bytes, {(failures == 0 ? "PASS" : "FAIL")}");
}

bool SameCorner(ModelCommon.UVBVertex x, ModelCommon.UVBVertex y, bool weights) =>
    Vector3.Distance(x.Position, y.Position) < 0.01f && x.U == y.U && x.V == y.V && (!weights || SameWeights(x, y));

bool SameWeights(ModelCommon.UVBVertex x, ModelCommon.UVBVertex y) => x.BPositions.Count == y.BPositions.Count &&
    x.BPositions.All(p => y.BPositions.Any(q => q.BoneIndex == p.BoneIndex && MathF.Abs(q.Position.W - p.Position.W) < 0.001f));

// What the build keeps from the game's files must come out byte for byte: the reserved head, bone data, bones, shadow
// and collision from Sora's file, and the texture entry as built (its source's, crown slots emptied for Roxas).
void Kept(string name, byte[] file, byte[] texture, string baseFile = "P_EX100.mdlx")
{
    var (back, game) = (Bar.Read(new MemoryStream(file)), ReadBar(Obj(baseFile)));
    Check(Bytes(back, Bar.EntryType.ModelCollision).SequenceEqual(Bytes(game, Bar.EntryType.ModelCollision)), $"{name}: collision changed");
    Check(Bytes(back, Bar.EntryType.ModelTexture).SequenceEqual(texture), $"{name}: texture entry changed");
    var (m1, m2) = (Bytes(game, Bar.EntryType.Model), Bytes(back, Bar.EntryType.Model));
    var (h1, h2) = (ReadModel(game), ReadModel(back));
    Check(m1.AsSpan(0, 0x90).SequenceEqual(m2.AsSpan(0, 0x90)), $"{name}: reserved head changed");
    Check(m1.AsSpan(0x90 + (int)h1.BoneDataOffset, 0x120).SequenceEqual(m2.AsSpan(0x90 + (int)h2.BoneDataOffset, 0x120)),
        $"{name}: bone data (part bones) changed");
    Check(m1.AsSpan(0x90 + (int)h1.BoneOffset, h1.BoneCount * 64).SequenceEqual(m2.AsSpan(0x90 + (int)h2.BoneOffset, h2.BoneCount * 64)),
        $"{name}: bones changed");
    // the game's model entry ends in 16 zero bytes after the shadow; OpenKH's writer doesn't add them
    var s1 = m1.AsSpan(0x90 + (int)h1.ModelHeader.Size);
    var s2 = m2.AsSpan(0x90 + (int)h2.ModelHeader.Size);
    Check(s2.Length <= s1.Length && s1[..s2.Length].SequenceEqual(s2) && !s1[s2.Length..].ContainsAnyExcept((byte)0),
        $"{name}: shadow changed");
    Console.WriteLine($"{name}: kept parts {(failures == 0 ? "PASS" : "FAIL")}");
}

byte[] Bytes(Bar bar, Bar.EntryType type)
{
    var s = Entry(bar, type).Stream;
    var b = new byte[s.Length];
    s.Position = 0;
    s.ReadExactly(b);
    return b;
}

string Extras(ModelSkeletal m) => $"{m.Groups.Count(g => g.Mesh.Vertices.Any(v => v.Color != null))} groups with vertex colours, " +
                                   $"{m.Groups.Count(g => g.Mesh.Vertices.Any(v => v.Normal != null))} with normals";

void CopyHd(string modelName, string dir, string asName = "P_EX100.mdlx")
{
    var hdOut = Path.Combine(dir, "remastered", "obj", asName);
    Directory.CreateDirectory(hdOut);
    foreach (var f in Directory.GetFiles(hdOut)) File.Delete(f);
    foreach (var f in Directory.GetFiles(Path.Combine(data, "remastered", "obj", modelName)))
        File.Copy(f, Path.Combine(hdOut, Path.GetFileName(f)));
    Console.WriteLine($"copied {Directory.GetFiles(hdOut).Length} HD textures ({modelName}) to {hdOut}");
}

// Writes src's HD texture n with its cloth tinted into hdDir (a copy of src's HD set). Checks first that the file is
// plain 32-bit BGRA and is texture n's HD (shrunk, it matches texture n best of the model's textures); after, that the
// folder's other textures are src's own. A pixel that isn't cloth keeps its bytes.
void TintClothes(string src, int n, string hdDir, (double Hue, double Chroma, double Light) tint)
{
    var srcDir = Path.Combine(data, "remastered", "obj", src);
    var raw = File.ReadAllBytes(Path.Combine(srcDir, $"-{n}.dds"));
    var (w, h) = (BitConverter.ToInt32(raw, 16), BitConverter.ToInt32(raw, 12));
    Check(BitConverter.ToInt32(raw, 88) == 32 && BitConverter.ToUInt32(raw, 92) == 0xFF0000 && BitConverter.ToUInt32(raw, 96) == 0xFF00
          && BitConverter.ToUInt32(raw, 100) == 0xFF && raw.Length == 128 + w * h * 4, $"{src} -{n}.dds isn't plain 32-bit BGRA");
    if (failures > 0) return;
    var images = ModelTexture.Read(new MemoryStream(Bytes(ReadBar(Obj(src)), Bar.EntryType.ModelTexture))).Images;
    double Off(int k) // mean RGB difference between the HD texture shrunk to texture k's size and texture k
    {
        var (idx, clut) = (images[k].GetData(), images[k].GetClut());
        var sw = (int)Math.Sqrt((double)idx.Length * w / h);
        if (sw * (idx.Length / sw) != idx.Length || w % sw != 0 || w / sw * (idx.Length / sw) != h) return double.MaxValue;
        var f = w / sw;
        double sum = 0;
        for (var i = 0; i < idx.Length; i++)
            for (var ch = 0; ch < 3; ch++) // HD bytes are B, G, R; the palette's R, G, B
            {
                double hd = 0;
                for (var dy = 0; dy < f; dy++)
                    for (var dx = 0; dx < f; dx++)
                        hd += raw[128 + (((i / sw) * f + dy) * w + (i % sw) * f + dx) * 4 + 2 - ch];
                sum += Math.Abs(hd / (f * f) - clut[idx[i] * 4 + ch]);
            }
        return sum / (idx.Length * 3);
    }
    var offs = Enumerable.Range(0, images.Count).Select(Off).ToList();
    Check(offs.IndexOf(offs.Min()) == n, $"{src} -{n}.dds isn't texture {n}'s HD (mean differences {string.Join(", ", offs.Select(o => o.ToString("0.0")))})");
    var output = (byte[])raw.Clone();
    var cache = new Dictionary<int, int>();
    var touched = 0;
    for (var i = 128; i < raw.Length; i += 4)
    {
        var key = raw[i] | raw[i + 1] << 8 | raw[i + 2] << 16;
        if (!cache.TryGetValue(key, out var bgr)) cache[key] = bgr = Tinted(raw[i + 2], raw[i + 1], raw[i], tint);
        if (bgr < 0) continue;
        (output[i], output[i + 1], output[i + 2]) = ((byte)bgr, (byte)(bgr >> 8), (byte)(bgr >> 16));
        touched++;
    }
    File.WriteAllBytes(Path.Combine(hdDir, $"-{n}.dds"), output);
    var names = Directory.GetFiles(srcDir).Select(Path.GetFileName).Order().ToList();
    Check(Directory.GetFiles(hdDir).Select(Path.GetFileName).Order().SequenceEqual(names)
          && names.Where(f => f != $"-{n}.dds").All(f => File.ReadAllBytes(Path.Combine(hdDir, f!)).SequenceEqual(File.ReadAllBytes(Path.Combine(srcDir, f!)))),
        $"{hdDir}: a texture other than -{n}.dds differs from {src}'s");
    Console.WriteLine($"{Path.GetFileName(hdDir)}: -{n}.dds tinted (hue {tint.Hue}, chroma {tint.Chroma}, lightness x{tint.Light}), " +
                      $"{touched} of {w * h} pixels; its match to texture {n}: {offs[n]:0.0} (others {string.Join(", ", offs.Where((_, k) => k != n).Select(o => o.ToString("0.0")))})");
}

// One colour tinted in OKLab: it keeps its lightness (scaled) and takes the tint's hue and chroma, scaled by its own
// chroma so the duller trousers stay duller than the jacket. Cloth is light, a little warm-yellow (Roxas's cream jacket
// and beige trousers), neither near-grey (metal, checks, the black shirt) nor strongly coloured (the red strap, the
// gutter); the weight eases in at those edges. -1 = not cloth (weight 0). Returns B | G << 8 | R << 16.
int Tinted(int r, int g, int b, (double Hue, double Chroma, double Light) t)
{
    static double Lin(int c) { var x = c / 255.0; return x <= 0.04045 ? x / 12.92 : Math.Pow((x + 0.055) / 1.055, 2.4); }
    static int Srgb(double x)
    {
        x = Math.Clamp(x, 0, 1);
        return (int)((x <= 0.0031308 ? x * 12.92 : 1.055 * Math.Pow(x, 1 / 2.4) - 0.055) * 255 + 0.5);
    }
    static double Smooth(double x, double a, double b) { var u = Math.Clamp((x - a) / (b - a), 0, 1); return u * u * (3 - 2 * u); }
    var (lr, lg, lb) = (Lin(r), Lin(g), Lin(b));
    var l = Math.Cbrt(0.4122214708 * lr + 0.5363325363 * lg + 0.0514459929 * lb);
    var m = Math.Cbrt(0.2119034982 * lr + 0.6806995451 * lg + 0.1073969566 * lb);
    var s = Math.Cbrt(0.0883024619 * lr + 0.2817188376 * lg + 0.6299787005 * lb);
    var (L, A, B) = (0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s, 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
                     0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s);
    var (C, hue) = (Math.Sqrt(A * A + B * B), (Math.Atan2(B, A) * 180 / Math.PI + 360) % 360);
    var wt = Smooth(L, 0.36, 0.48) * Smooth(C, 0.020, 0.028) * (1 - Smooth(C, 0.09, 0.12)) * (1 - Smooth(Math.Abs(hue - 92), 28, 42));
    if (wt <= 0) return -1;
    var c = t.Chroma * Math.Clamp(C / 0.056, 0.55, 1.15);
    var (L2, A2, B2) = (L + (L * t.Light - L) * wt, A + (c * Math.Cos(t.Hue * Math.PI / 180) - A) * wt, B + (c * Math.Sin(t.Hue * Math.PI / 180) - B) * wt);
    var (l3, m3, s3) = (Math.Pow(L2 + 0.3963377774 * A2 + 0.2158037573 * B2, 3), Math.Pow(L2 - 0.1055613458 * A2 - 0.0638541728 * B2, 3),
                        Math.Pow(L2 - 0.0894841775 * A2 - 1.2914855480 * B2, 3));
    return Srgb(-0.0041960863 * l3 - 0.7034186147 * m3 + 1.7076147010 * s3) | Srgb(-1.2684380046 * l3 + 2.6097574011 * m3 - 0.3413193965 * s3) << 8
           | Srgb(4.0767416621 * l3 - 3.3077115913 * m3 + 0.2309699292 * s3) << 16;
}

void Check(bool ok, string what)
{
    if (!ok && failures++ < 20) Console.WriteLine("FAIL: " + what);
}

void Save(string dir, byte[] file, string asName = "P_EX100.mdlx")
{
    var path = Path.Combine(dir, "obj", asName);
    Directory.CreateDirectory(Path.GetDirectoryName(path)!);
    File.WriteAllBytes(path, file);
    Console.WriteLine("wrote " + path);
}
