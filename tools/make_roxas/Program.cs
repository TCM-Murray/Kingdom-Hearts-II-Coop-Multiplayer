// Roxas's body on Sora's skeleton (TODO 3.30, MODLOG sessions 112-114), built from this PC's own game
// files with OpenKH's library. Nothing from the game goes into git (build/ is ignored) or into the package: Prepare.cs runs
// this on each player's PC.
// Keeps Sora's P_EX100.mdlx (bones, part bones, shadow, collision: L2406), puts in Roxas's P_EX110 mesh groups with
// their headers (F1422) and his texture entry with the crown's slots emptied (F1429), and moves his own weights to each
// bone's twin where the two skeletons match (F1428), else to Sora's nearest weighted bone (F1423); a body bone on Roxas's
// middle whose nearest Sora bone is on one side goes to its first parent Sora has at the same place, or the first
// bone above it that his own mesh rides, instead (L2411, F1438).
// Self-check first: Sora rebuilt from his own mesh through the same code must decode back the same.
// Run from the repo root: dotnet run --project tools/make_roxas [-- <data\kh2> <out dir>]
// Writes <out>/obj/P_EX100.mdlx + Roxas's HD textures in <out>/remastered/obj/P_EX100.mdlx/, <out>_check/ with
// Sora rebuilt and his own HD set (for a no-change bench), <out>_closeup/ with Roxas's close-up under Sora's close-up
// name (step 2b, for a first look), and <out>_look/ with the look row (00objentry.bin plus the files it names, step 3
// below; Valor, Wisdom and Master twins with their clothes tinted; Anti, Limit and Final in outfits of their own, step 2c; the costume worlds' looks, step 4; Pride
// Lands' lion recoloured, step 5). Exit code 1 if a check fails.
using System.Numerics;
using System.Security.Cryptography;
using System.Text;
using OpenKh.Kh2;
using OpenKh.Kh2.Models;
using OpenKh.Kh2.Models.VIF;
using OpenKh.Kh2.TextureFooter;

var players = Prepare.From(args); // the players' run, on their own PC; null = a developer's run of this file alone
if (players != null && !players.Begin()) return players.Code;
var data = players?.Data ?? (args.Length > 0 ? args[0] : @"D:\SteamLibrary\steamapps\common\KINGDOM HEARTS openkh\data\kh2");
var outDir = players?.RoxasOut ?? (args.Length > 1 ? args[1] : Path.Combine("build", "mod_assets", "roxas"));
var failures = 0;

// 3. (before 1 and 2: the game's start waits for these rows, Prepare.cs's Early) The look row: Sora's row with its own model name, as his world costumes have (F1442), so the copy can wear Roxas
// while every Sora stays Sora. Its id sits far above the game's highest (other mods add theirs right after it) and
// clear of the ids the lookup swaps for a party member's (L2412). shortcut: a loose whole table, for the bench only;
// shipping needs a mod.yml objentry patch, since a whole table would wipe other mods' rows.
// Each Sora body (base, Drive Forms 1-6 as the game's form record lists them) and its Roxas twin row: the body's row
// with its own model name, so the twin keeps that body's motions and its effects file (a row's .a.us and HD sets go by
// its model name, F1442; every body has its own .a.us, F1446). Ids fixed here: new pairs get new ids, old ones never move.
(uint Sora, uint Twin)[] pairs = { (0x54, 0x5A5A), (0x55, 0x5A5B), (0x56, 0x5A5C), (0x57, 0x5A5D), (0x58, 0x5A5E),
                                   (0x59, 0x5A5F), (0x95D, 0x5A60),
    // World costumes (your pick 2026-12-19: Roxas's own model there too, recoloured per world), each world's base, Valor,
    // Wisdom, Master, Final, Anti, Limit: Halloween Town, Space Paranoids, Timeless River, Christmas Town.
    (0x2B5, 0x5A67), (0x3E6, 0x5A68), (0x3E7, 0x5A69), (0x3E8, 0x5A6A), (0x3E9, 0x5A6B), (0x3EA, 0x5A6C), (0x95E, 0x5A6D),
    (0x656, 0x5A6E), (0x669, 0x5A6F), (0x66B, 0x5A70), (0x66D, 0x5A71), (0x66F, 0x5A72), (0x671, 0x5A73), (0x960, 0x5A74),
    (0x657, 0x5A75), (0x66A, 0x5A76), (0x66C, 0x5A77), (0x66E, 0x5A78), (0x670, 0x5A79), (0x672, 0x5A7A), (0x961, 0x5A7B),
    (0x955, 0x5A7C), (0x956, 0x5A7D), (0x957, 0x5A7E), (0x958, 0x5A7F), (0x959, 0x5A80), (0x95A, 0x5A81), (0x95F, 0x5A82) };
// Sora's close-ups (base, Valor, Wisdom, Master, Final, Limit: F1463) and their twins: each twin's file is Roxas's
// close-up from step 2b (Valor's, Wisdom's, Master's and Final's HD clothes then tinted below); close-up rows load
// no .a. file.
(uint Sora, uint Twin)[] closeups = { (0x108, 0x5A61), (0xC8, 0x5A62), (0x5F9, 0x5A63), (0x5FA, 0x5A64), (0x5FB, 0x5A65),
                                      (0x97F, 0x5A66),
    // World costumes' close-ups (Timeless River has none): Halloween Town, Space Paranoids, Christmas Town.
    (0x715, 0x5A83), (0x716, 0x5A84), (0x717, 0x5A85), (0x718, 0x5A86), (0x719, 0x5A87), (0x980, 0x5A88),
    (0x695, 0x5A89), (0x696, 0x5A8A), (0x697, 0x5A8B), (0x698, 0x5A8C), (0x69A, 0x5A8D), (0x987, 0x5A8E),
    (0x981, 0x5A8F), (0x982, 0x5A90), (0x983, 0x5A91), (0x984, 0x5A92), (0x985, 0x5A93), (0x986, 0x5A94) };
// Pride Lands' lion (your picks 2026-12-20: Roxas has no lion, so the client's is Sora's own, recoloured; no Drive
// there): its body, then its close-up. Step 5 writes their files, not step 3's Roxas.
(uint Sora, uint Twin)[] lions = { (0x28A, 0x5A95), (0x5D1, 0x5A96) };
// Sora in his old clothes, from his waking in Twilight Town to the fairies' tower (TODO 3.32, 3.34): his body P_EX120,
// the bodies the fairies dye red, green and blue (cutscene objects: no .a. file), his close-up. Step 3b's files.
(uint Sora, uint Twin)[] oldClothes = { (0x6C1, 0x5A97), (0x878, 0x5A98), (0x879, 0x5A99), (0x87A, 0x5A9A), (0x6DD, 0x5A9B) };
var all = pairs.Concat(closeups).Concat(lions).Concat(oldClothes).ToArray();
var gameTable = File.ReadAllBytes(Path.Combine(data, "00objentry.bin"));
var rows = Objentry.Read(new MemoryStream(gameTable));
var rowsEnd = 8 + rows.Count * 0x60;
var tail = gameTable[rowsEnd..]; // the game's file pads the table to 16 bytes with 0xCD
byte[] Table(IEnumerable<Objentry> r) { var t = new MemoryStream(); Objentry.Write(t, r); t.Write(tail); return t.ToArray(); }
Check(Table(rows).SequenceEqual(gameTable), "the object table doesn't write back byte for byte");
// The game's row alone, read anew: reading the whole table for each took seconds, and the game's start waits here.
Objentry Fresh(uint id) => Objentry.Read(new MemoryStream([.. gameTable[..4], 1, 0, 0, 0, .. gameTable.AsSpan(8 + rows.FindIndex(r => r.ObjectId == id) * 0x60, 0x60)]))[0];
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
var lookRows = Objentry.Read(new MemoryStream(lookTable)).ToDictionary(r => r.ObjectId);
foreach (var (soraId, twinId) in all)
    Check(OnlyName(lookRaw[twinId], gameRaw[soraId], true) && Name(lookRaw[twinId]) == twinName[soraId]
          && lookRows[twinId] is var back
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
if (players != null) players.Early(twinRows);

players?.Step("Roxas");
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
// arms, F1428). shortcut: a bone without a twin goes to the nearest weighted Sora bone by rest place; those over 3
// units away (F1423, hair, collar, hip pieces) may bend oddly. Middle stays middle: a body bone on Roxas's middle whose
// nearest Sora bone is on one side (the crotch and seat took Sora's small hanging pieces, L2411, F1435) goes up its
// parents to the first one Sora has (same place, parent at the same place), as Roxas's own rig hangs it, then up
// Sora's parents to the first one his own mesh rides (his bone 3, where the legs hang, carries none: F1438). The head is
// left out of that rule; its two lowest hair pieces ride the neck (Nape). Bones on one side riding those pieces (18, 33)
// stay until a look says; the shirt's front hem (224, 226), which his rig hangs from the spine, goes to Sora's spine as its
// middle does (F1503, TODO 3.35).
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
Check(InBody(roxFile, "P_EX100").SequenceEqual(roxFile), "the base twin in Sora's own file doesn't write back byte for byte");
CopyHd("P_EX110.mdlx", outDir); // Roxas's textures and face blocks are all kept, so his HD set fits under Sora's name (L2407)

// 2c. Roxas's other outfits, one per Drive Form (your pick 2026-12-27; step 3 puts them on, outside the costume worlds): Shadow
// Roxas for Anti, the Organization coat with its hood up for Limit and down for Final. Shadow Roxas and the pajamas have P_EX110's
// bones (F1556), so step 2's rules fit; the coats have their own (Dress). A developer's run also makes the pajamas, which no
// form wears yet, and writes each outfit to <out>_<outfit>/ under Sora's name, for a look.
var outfits = new Dictionary<string, (byte[] File, string Source)>();
foreach (var (source, outfit, form) in new[] { ("P_EX130.mdlx", "shadow", "P_EX100_HTLF"), ("N_EX820.mdlx", "hood", "P_EX100_KH1F"),
                                               ("N_EX830.mdlx", "coat", "P_EX100_ULTF"), ("P_EX110_NPC_PAJAMAS.mdlx", "pajamas", "") })
{
    if (players != null && form == "") continue;
    Console.WriteLine($"-- {outfit}");
    var (outBar, wornBar) = (ReadBar(Obj("P_EX100.mdlx")), ReadBar(Obj(source)));
    var coat = source.StartsWith("N_");
    // Shadow Roxas's Struggle bat is a mesh group of its own on a bone P_EX110 lacks (230): left out, the Keyblade is in that hand.
    ModelSkeletal Worn(Bar bar)
    {
        var m = ReadModel(bar);
        if (coat) Dress(sora, m, rox, map);
        else m.Groups.RemoveAll(g => g.Mesh.Vertices.All(v => v.BPositions.All(b => b.BoneIndex >= roxSrc.Bones.Count)));
        return m;
    }
    var worn = Worn(wornBar);
    var wornMap = coat ? null : BodyMap(ReadModel(outBar), worn);
    if (failures > 0) return 1;
    var wornTexture = NoSlots(Bytes(wornBar, Bar.EntryType.ModelTexture), crown.BaseSlotIndex, crown.MaximumSlotIndex);
    var wornFile = WriteMdlx(outBar, Rebind(ReadModel(outBar), worn, i => wornMap?[i] ?? i), new MemoryStream(wornTexture));
    Verify(outfit, wornFile, Worn(ReadBar(Obj(source))), sameWeights: coat);
    Kept(outfit, wornFile, wornTexture);
    if (failures > 0) return 1;
    if (form != "") outfits[form] = (wornFile, source);
    if (players != null) continue;
    Save(outDir + "_" + outfit, wornFile);
    CopyHd(source, outDir + "_" + outfit);
}

// 2d. Riku (P_EH000) with his own build, playing Sora's motions as they are (a try-out, a developer's run only; TODO 3.41). His hips
// stand 1.085 times as high as Sora's and his arms are as much longer, so he is made at Sora's size: Sora's bone tree with Riku's
// lengths, for the game to draw 1.085 times bigger (the actor's own scale, F1364).
if (players == null)
{
    const float size = 1.085f;
    var (bar, rikuBar) = (ReadBar(Obj("P_EX100.mdlx")), ReadBar(Obj("P_EH000.mdlx")));
    var (tree, riku) = (ReadModel(bar), ReadModel(rikuBar));
    var (sm, rm) = (ModelCommon.GetBoneMatrices(tree.Bones), ModelCommon.GetBoneMatrices(riku.Bones));
    var (sr, rr) = (tree.BoneData.BoneReferences, riku.BoneData.BoneReferences);
    const int head = 0, neck = 4, chest = 8, collar = 16, shoulder = 20, elbow = 24, hand = 28, hip = 32, knee = 36, ankle = 40, toe = 44;
    const int pelvis = 2, waist = 31, back = 34; // Riku's bones; the pelvis has the same number in both
    Vector3 Small(Vector3 v) => v / size + new Vector3(0, 0, sm[sr[hip]].M43 - rm[rr[hip]].M43 / size); // his place at Sora's size, the thighs in line
    // Riku's bone -> Sora's: the same joints, and all under each elbow (the same tree in both).
    const int spine = 65, nape = 68; // Sora's: the spine's first bone, at the hips; the one both collars and the neck hang from
    var twin = new Dictionary<int, int> { [pelvis] = pelvis, [waist] = spine, [back] = 66 };
    foreach (var j in new[] { head, neck, chest, collar, collar + 1, shoulder, shoulder + 1, hip, hip + 1, knee, knee + 1, ankle, ankle + 1, toe, toe + 1 }) twin[rr[j]] = sr[j];
    foreach (var j in new[] { elbow, elbow + 1 })
        foreach (var b in Under(riku, rr[j]))
        {
            twin[b] = b - rr[j] + sr[j];
            Check(b == rr[j] || riku.Bones[b].ParentIndex - rr[j] + sr[j] == tree.Bones[twin[b]].ParentIndex, $"Riku's arm bone {b}: another parent than Sora's {twin[b]}");
        }
    if (failures > 0) return 1;
    var his = twin.ToDictionary(p => p.Value, p => p.Key);
    int Joint(int b) { do b = tree.Bones[b].ParentIndex; while (b >= 0 && !his.ContainsKey(b)); return b; }
    static Quaternion Turn(Vector3 a, Vector3 b) => Quaternion.Normalize(new Quaternion(Vector3.Cross(a, b), 1 + Vector3.Dot(a, b)));
    // Where each of Sora's bones goes: as far from its joint as Riku's; in arms and legs along Sora's own direction, as the motions
    // turn them. A bone without a twin stays as far from its joint as on Sora, and so do those whose place motions set: the thighs, the
    // spine's first bone, and the collars (11 motions set the left one, F1658: off Sora's, that shoulder jumped as they ended). The nape
    // takes the collars to Riku's height instead.
    var limbs = new[] { elbow, hand, knee, ankle }.SelectMany(j => new[] { sm[sr[j]].Translation, sm[sr[j + 1]].Translation }).ToList();
    var place = new Vector3[tree.Bones.Count];
    var turn = new Dictionary<int, Quaternion>();
    for (var b = 0; b < place.Length; b++)
    {
        var (own, j) = (sm[b].Translation, Joint(b));
        if (b == nape) place[b] = Small((rm[rr[collar]].Translation + rm[rr[collar + 1]].Translation) / 2) + own - (sm[sr[collar]].Translation + sm[sr[collar + 1]].Translation) / 2;
        else if (b == sr[collar] || b == sr[collar + 1]) place[b] = place[nape] + own - sm[nape].Translation;
        else if (tree.Bones[b].ParentIndex < 0 || !his.TryGetValue(b, out var r) || b == pelvis || b == spine || b == sr[hip] || b == sr[hip + 1])
            place[b] = j < 0 || j == pelvis ? own : place[j] + own - sm[j].Translation;
        else if (j is < 0 or pelvis or spine) place[b] = Small(rm[r].Translation); // those two sit elsewhere on him: from his own place
        else
        {
            var d = Small(rm[r].Translation) - Small(rm[his[j]].Translation);
            if (d.Length() > 0.01f && limbs.Any(l => Vector3.Distance(l, own) < 0.01f))
            {
                var along = Vector3.Normalize(own - sm[j].Translation);
                turn[j] = Turn(Vector3.Normalize(d), along);
                d = along * d.Length();
            }
            place[b] = place[j] + d;
        }
    }
    var set = his.Keys.Append(nape).ToHashSet(); // Sora has two or three bones at one joint: the ones above go where the joint went
    for (var b = place.Length - 1; b > 3; b--)
        if (!set.Contains(b) && Kids(tree, b).Where(k => set.Contains(k) && Vector3.Distance(sm[k].Translation, sm[b].Translation) < 0.01f).ToList() is { Count: > 0 } kids)
        {
            place[b] = place[kids[0]];
            set.Add(b);
        }
    for (var b = 0; b < place.Length; b++)
    {
        var bone = tree.Bones[b];
        // Its length to the next bone, kept as the scale's fourth number: a leg's solver reads that, not the knee's place (F1656).
        if (bone.ScaleW != 0 && Kids(tree, b).Where(k => MathF.Abs(Vector3.Distance(sm[k].Translation, sm[b].Translation) - bone.ScaleW) < 0.01f).ToList() is { Count: > 0 } next)
            bone.ScaleW = Vector3.Distance(place[next[0]], place[b]);
        if (bone.ParentIndex < 0) continue;
        Matrix4x4.Invert(sm[bone.ParentIndex], out var into);
        var local = Vector3.TransformNormal(place[b] - place[bone.ParentIndex], into);
        (bone.TranslationX, bone.TranslationY, bone.TranslationZ) = (local.X, local.Y, local.Z);
    }
    var built = ModelCommon.GetBoneMatrices(tree.Bones);
    Check(Enumerable.Range(0, place.Length).All(b => Vector3.Distance(built[b].Translation, place[b]) < 0.05f), "Riku's bones aren't where they were put");
    foreach (var j in new[] { head, neck, chest, collar, collar + 1, shoulder, shoulder + 1 })
        Check(Vector3.Distance(built[sr[j]].Translation, Small(rm[rr[j]].Translation)) < 0.3f, $"Riku's joint {j} sits {Vector3.Distance(built[sr[j]].Translation, Small(rm[rr[j]].Translation)):0.0} off his own");
    // On his own rig small bones hold the vest's hem off the shirt; Sora has none. So the vest's lower part bends with the shirt right under
    // it, which keeps the gap; the shirt it hides goes in, out of sight, and moves with the vest over it; the zip goes with its cloth.
    var vertices = riku.Groups.SelectMany(g => g.Mesh.Vertices).ToList();
    List<ModelCommon.BPosition> Shares(IEnumerable<(int Bone, float W)> w)
    {
        var kept = w.GroupBy(x => x.Bone).Select(g => (g.Key, W: g.Sum(x => x.W))).Where(x => x.W > 0.02f).ToList();
        return kept.Select(x => new ModelCommon.BPosition(new Vector4(0, 0, 0, x.W / kept.Sum(k => k.W)), x.Key)).ToList();
    }
    static IEnumerable<(int, float)> Part(ModelCommon.UVBVertex v, float w) => v.BPositions.Select(b => (b.BoneIndex, w * b.Position.W));
    var arms = new[] { rr[shoulder], rr[shoulder + 1] }.SelectMany(j => Under(riku, j)).ToHashSet();
    var onChest = Under(riku, rr[chest]).Where(b => !arms.Contains(b)).ToHashSet();
    var (cloth, body) = (riku.Groups[1].Mesh.Vertices.Where(v => v.BPositions.All(b => onChest.Contains(b.BoneIndex))).ToList(), riku.Groups[0].Mesh);
    var zip = body.Triangles.Where(t => t.All(i => body.Vertices[i] is { U: >= 3969, Position.Y: > 115 })).SelectMany(t => t.Select(i => body.Vertices[i])).ToHashSet(); // its teeth's own strip of the texture
    var vest = cloth.Concat(zip).ToHashSet();
    bool Shirt(ModelCommon.UVBVertex v) => !vest.Contains(v) && v.BPositions.All(b => b.BoneIndex is pelvis or waist or back || b.BoneIndex == rr[chest]);
    List<ModelCommon.UVBVertex[]> Faces(Func<ModelCommon.UVBVertex, bool> of) => riku.Groups.SelectMany(g => g.Mesh.Triangles.Select(t => t.Select(i => g.Mesh.Vertices[i]).ToArray()))
        .Where(t => t.All(of) && Vector3.Cross(t[1].Position - t[0].Position, t[2].Position - t[0].Position).Length() > 0.001f).ToList();
    var (shirtFaces, vestFaces, hem) = (Faces(Shirt), Faces(vest.Contains), cloth.Min(v => v.Position.Y));
    List<(int, float)> At(Vector3 p, List<ModelCommon.UVBVertex[]> faces) // the weights of the nearest point on these faces
    {
        var (t, w) = faces.Select(t => (t, W: Nearest(p, t[0].Position, t[1].Position, t[2].Position)))
            .MinBy(x => Vector3.DistanceSquared(p, x.W.X * x.t[0].Position + x.W.Y * x.t[1].Position + x.W.Z * x.t[2].Position));
        return Part(t[0], w.X).Concat(Part(t[1], w.Y)).Concat(Part(t[2], w.Z)).ToList();
    }
    var hidden = new List<(ModelCommon.UVBVertex V, Vector3 In)>();
    foreach (var v in vertices.Where(v => Shirt(v) && v.Position.Y > hem - 0.5f))
    {
        var side = (v.Position - rm[rr[chest]].Translation) with { Y = 0 };
        if (side.Length() < 1 || !vestFaces.Any(t => Hits(v.Position, Vector3.Normalize(side), t[0].Position, t[1].Position, t[2].Position))) continue;
        var far = side.Z < -0.3f * side.Length() ? MathF.Max(3, 0.85f * side.Length()) : 3; // his back bows out past the vest as he curls up; by the open front only a little
        hidden.Add((v, Vector3.Normalize(side) * far * Math.Clamp((v.Position.Y - hem + 1) / 6, 0.25f, 1)));
    }
    Check(zip.Count > 0 && hidden.Count > 50, $"Riku's vest: {zip.Count} points of the zip, {hidden.Count} of the shirt under it");
    foreach (var v in cloth.Where(v => v.Position.Y < hem + 20))
    {
        var f = Math.Clamp((hem + 20 - v.Position.Y) / 10, 0, 1); // the armholes stay with the shoulders
        v.BPositions = Shares(At(v.Position, shirtFaces).Select(x => (x.Item1, f * x.Item2)).Concat(Part(v, 1 - f)));
    }
    foreach (var v in zip) v.BPositions = Shares(Part(cloth.MinBy(c => Vector3.DistanceSquared(c.Position, v.Position))!, 1));
    foreach (var (pull, on) in new[] { (202, cloth), (208, vertices.Where(Shirt).ToList()) }) // the vest's zip pull and the shirt's: each in one piece
    {
        var piece = vertices.Where(v => v.BPositions.All(b => b.BoneIndex == pull)).ToList();
        var top = piece.MaxBy(v => v.Position.Y)!.Position;
        var shares = Shares(Part(on.MinBy(c => Vector3.DistanceSquared(c.Position, top))!, 1));
        foreach (var v in piece) v.BPositions = shares;
    }
    foreach (var (v, into) in hidden)
    {
        v.BPositions = Shares(At(v.Position, vestFaces));
        v.Position -= into;
    }
    int Up(int b) { while (!twin.ContainsKey(b)) b = riku.Bones[b].ParentIndex; return b; } // hair, vest and pockets go with the joint they hang from
    foreach (var v in vertices)
    {
        var at = Vector3.Zero;
        foreach (var b in v.BPositions)
        {
            var (r, t) = (Up(b.BoneIndex), twin[Up(b.BoneIndex)]);
            at += b.Position.W * (t is pelvis or spine ? Small(v.Position) // these two sit elsewhere on him: in line by the thighs
                : place[t] + Vector3.Transform(Small(v.Position) - Small(rm[r].Translation), turn.GetValueOrDefault(t, Quaternion.Identity)));
        }
        v.Position = at;
        v.BPositions = Shares(v.BPositions.Select(b => (twin[Up(b.BoneIndex)], b.Position.W)));
    }
    var rikuTexture = NoSlots(Bytes(rikuBar, Bar.EntryType.ModelTexture), crown.BaseSlotIndex, crown.MaximumSlotIndex);
    var rikuFile = WriteMdlx(bar, Rebind(tree, riku, i => i), new MemoryStream(rikuTexture));
    Verify("Riku with Sora's motions", rikuFile, riku, sameWeights: true);
    if (failures > 0) return 1;
    Save(outDir + "_riku", rikuFile);
    CopyHd("P_EH000.mdlx", outDir + "_riku");
}

// 2b. Roxas's close-up (H_EX510) on Sora's (H_EX500). Both repeat their field skeleton's first bones (F1460), so the body
// takes step 2's rules on the close-up pair. Their faces move by bones, not texture animation (F1462): each head bone
// goes to the Sora head bone in the same part (the jaw and what hangs on it, the rest of the face, the hair) whose
// carried vertices' centre sits nearest to its own, so his chin (Sora has none) rides the jaw and his teeth Sora's.
// Every mesh group goes to part 0, as all of Sora's are: his eyes, hair strips and small clothes pieces are part 1, and a
// scene that hides Sora's close-up lists parts 1 to 31 as shown, so they stayed in the air (TODO 3.37, F1564).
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
var hRox = OnePart(ReadModel(hRoxBar));
var hMap = BodyMap(hSora, hRox);
if (failures > 0) return 1;
FaceMap(hSora, hRox, hMap, (130, 142), (132, 158));
if (failures > 0) return 1;
var hTexture = Bytes(hRoxBar, Bar.EntryType.ModelTexture);
var hFile = WriteMdlx(hSoraBar, Rebind(hSora, hRox, i => hMap[i]), new MemoryStream(hTexture));
var hRoxSrc = OnePart(ReadModel(ReadBar(Obj("H_EX510.mdlx"))));
Console.WriteLine($"Roxas's close-up: {Extras(hRoxSrc)}");
Verify("Roxas's close-up on Sora's", hFile, hRoxSrc, sameWeights: false);
Kept("Roxas's close-up on Sora's", hFile, hTexture, "H_EX500.mdlx");
if (failures > 0) return 1;
Save(outDir + "_closeup", hFile, "H_EX500.mdlx");
CopyHd("H_EX510.mdlx", outDir + "_closeup", "H_EX500.mdlx");

players?.Step("Roxas's forms and close-ups");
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
    var (wornBody, wornHd) = outfits.GetValueOrDefault(body, (roxFile, "P_EX110.mdlx"));
    File.WriteAllBytes(Path.Combine(lookDir, "obj", twin + ".mdlx"), InBody(wornBody, body));
    var aus = File.ReadAllBytes(Obj(body + ".a.us"));
    File.WriteAllBytes(Path.Combine(lookDir, "obj", twin + ".a.us"), WithFace(aus, roxAus, body));
    CopyHd(wornHd, lookDir, twin + ".mdlx");
    CopyHd(body + ".a.us", lookDir, twin + ".a.us");
    var hd = Directory.GetFiles(Path.Combine(lookDir, "remastered", "obj", twin + ".a.us")).OrderBy(f => int.Parse(Path.GetFileNameWithoutExtension(f)[1..])).ToList();
    // Christmas Town's faces stand in a column (512x1024); the patch above gave it Roxas's picture and layout, so his HD.
    bool FaceSize(string f) => Dds(f) is (1024, 512) or (512, 1024);
    Check(FaceSize(hd[^1]) && hd.Count(FaceSize) == 1, $"{body}.a.us: its face HD isn't the one last 1024x512 (or 512x1024) texture");
    File.Copy(roxFaceHd, hd[^1], true);
}
if (failures > 0) return 1;
foreach (var (soraId, _) in closeups)
{
    // Each close-up's own bones, shadow and collision with step 2b's bone map: Halloween Town's and Space Paranoids' have
    // the base tree, bone for bone, but their face bones stand elsewhere (from bone 167) and their costumes ride other
    // bones, so the map stays the base one's; a close-up the same as the base one must give the base build byte for byte.
    var (twin, body) = (twinName[soraId], Name(gameRaw[soraId]) + ".mdlx");
    var cBar = ReadBar(Obj(body));
    var cSora = ReadModel(cBar);
    Check(cSora.Bones.Count == hSora.Bones.Count && cSora.Bones.Zip(hSora.Bones).All(p => p.First.ParentIndex == p.Second.ParentIndex),
        $"{body}: its bone tree isn't the base close-up's");
    if (failures > 0) return 1;
    var sameAsBase = File.ReadAllBytes(Obj(body)).SequenceEqual(File.ReadAllBytes(Obj("H_EX500.mdlx")))
                     || Bytes(cBar, Bar.EntryType.Model).SequenceEqual(Bytes(ReadBar(Obj("H_EX500.mdlx")), Bar.EntryType.Model));
    var cFile = WriteMdlx(cBar, Rebind(cSora, hRox, i => hMap[i]), new MemoryStream(hTexture)); // replaces cBar's model entry
    Verify(twin, cFile, hRoxSrc, sameWeights: false);
    Check(Parts(ReadModel(Bar.Read(new MemoryStream(cFile)))).IsSubsetOf(Parts(cSora)), $"{twin}: a mesh group has a part Sora's close-up doesn't");
    Kept(twin, cFile, hTexture, body);
    Console.WriteLine($"{twin}: {(cFile.SequenceEqual(hFile) ? "the base build" : "its own build")}");
    if (sameAsBase) Check(cFile.SequenceEqual(hFile), $"{twin}: Sora's close-up there has the base one's model, but its build isn't the base build");
    File.WriteAllBytes(Path.Combine(lookDir, "obj", twin + ".mdlx"), cFile);
    CopyHd("H_EX510.mdlx", lookDir, twin + ".mdlx");
}
if (failures > 0) return 1;
// 3b. The old clothes: their skeletons aren't the usual Sora's (10 bones more, the rest in another order), so Roxas goes on
// them by step 2's rules on their own bones. The fairies' three bodies have his clothes dyed as theirs.
var oldDyes = new Dictionary<uint, (double Hue, double Chroma, double Light)>
{
    [0x878] = (27, 0.13, 0.72), [0x879] = (145, 0.11, 0.80), [0x87A] = (258, 0.11, 0.78),
};
foreach (var (soraId, _) in oldClothes)
{
    var (body, twin, closeup) = (Name(gameRaw[soraId]), twinName[soraId], soraId == oldClothes[^1].Sora);
    var oBar = ReadBar(Obj(body + ".mdlx"));
    var oSora = ReadModel(oBar);
    var oRox = closeup ? hRox : rox;
    var oMap = BodyMap(oSora, oRox);
    if (failures > 0) return 1;
    if (closeup) FaceMap(oSora, oRox, oMap, (130, 152), (132, 168));
    if (failures > 0) return 1;
    var oTexture = closeup ? hTexture : roxTexture;
    var oFile = WriteMdlx(oBar, Rebind(oSora, oRox, i => oMap[i]), new MemoryStream(oTexture));
    Verify(twin, oFile, closeup ? hRoxSrc : roxSrc, sameWeights: false);
    Kept(twin, oFile, oTexture, body + ".mdlx");
    if (failures > 0) return 1;
    File.WriteAllBytes(Path.Combine(lookDir, "obj", twin + ".mdlx"), oFile);
    CopyHd(closeup ? "H_EX510.mdlx" : "P_EX110.mdlx", lookDir, twin + ".mdlx");
    if (oldDyes.TryGetValue(soraId, out var dye))
        TintClothes("P_EX110.mdlx", 0, Path.Combine(lookDir, "remastered", "obj", twin + ".mdlx"), dye);
    if (soraId != oldClothes[0].Sora) continue;
    File.WriteAllBytes(Path.Combine(lookDir, "obj", twin + ".a.us"), WithFace(File.ReadAllBytes(Obj(body + ".a.us")), roxAus, body));
    CopyHd(body + ".a.us", lookDir, twin + ".a.us");
    var hd = Directory.GetFiles(Path.Combine(lookDir, "remastered", "obj", twin + ".a.us")).OrderBy(f => int.Parse(Path.GetFileNameWithoutExtension(f)[1..])).ToList();
    Check(Dds(hd[^1]) == (1024, 512) && hd.Count(f => Dds(f) == (1024, 512)) == 1, $"{body}.a.us: its face HD isn't the one last 1024x512 texture");
    File.Copy(roxFaceHd, hd[^1], true);
}
if (failures > 0) return 1;
// Drive Form colours (your picks 2026-12-19: the medium set, Master's yellow a bit stronger; Limit and Anti stay plain; a form
// with an outfit of its own, step 2c, keeps that one's colours, so Final's white is left on its close-up only):
// each form twin's clothes texture (P_EX110's texture 0, H_EX510's 1: F1467) tinted in its HD copy, the one the PC game
// draws (F1468). OKLCH hue in degrees, chroma, lightness scale. shortcut: the 256-colour texture inside the model stays
// plain (a game without the HD textures would show plain clothes); tint its palette too if that's ever needed.
var tints = new Dictionary<string, (double Hue, double Chroma, double Light)>
{
    ["BTLF"] = (27, 0.13, 0.72), ["MAGF"] = (258, 0.11, 0.78), ["TRIF"] = (86, 0.15, 0.93), ["ULTF"] = (250, 0.016, 1.10),
};
foreach (var (soraId, _) in all.Where(p => !outfits.ContainsKey(Name(gameRaw[p.Sora]))))
    if (Name(gameRaw[soraId]).Split('_') is { Length: 3 } parts && tints.TryGetValue(parts[^1], out var tint)) // P_EX100_BTLF, not P_EX100_NM_BTLF
    {
        var (src, clothes) = closeups.Any(p => p.Sora == soraId) ? ("H_EX510.mdlx", 1) : ("P_EX110.mdlx", 0);
        TintClothes(src, clothes, Path.Combine(lookDir, "remastered", "obj", twinName[soraId] + ".mdlx"), tint);
    }
// Anti's Shadow Roxas darker than the game's own (your ask 2026-12-27): his colours times this, in the HD textures only, as above.
const double antiShade = 0.5;
foreach (var (soraId, _) in all.Where(p => Name(gameRaw[p.Sora]) == "P_EX100_HTLF"))
    Darken(Path.Combine(lookDir, "remastered", "obj", twinName[soraId] + ".mdlx"), antiShade);
if (failures > 0) return 1;
players?.Step("Roxas's outfits in other worlds");
// 4. World costumes (your picks 2026-12-20): every HD texture of a costume twin (and its HUD portrait) in that world's
// colours, taken from Sora's there; every form in a world keeps the world's look, only Space Paranoids' lines take
// the form's colour. Halloween and Christmas Town dull skin and hair as Sora's (chroma x0.5, lightness x0.95);
// Space Paranoids turns every colour blue-grey (hue 230, chroma x0.23), Timeless River grey. Jacket and trousers
// (apart by hue) take the world's tints; Space Paranoids also gives Roxas's whites, reds and every clothes piece's
// edge Sora's line colour for the form (F1472). Roles: field P_EX110 -0 clothes, -1 face, hair, skin, -2 eyes, -3
// mouths; close-up H_EX510 -1 clothes, -0 face, -2 hair and skin (the Drive tints above check both clothes indices).
// Per world: jacket and trousers tints (OKLCH hue, chroma, lightness scale); Sora's own Space Paranoids line colour
// per form (L, C, h of the brightest half of his P_EX100_TR* -0 pixels with alpha under 64); seam width in texels.
var worldTints = new Dictionary<string, ((double Hue, double Chroma, double Light) Jacket, (double Hue, double Chroma, double Light) Trousers)>
{
    ["NM"] = ((300, 0.008, 0.42), (300, 0.008, 0.42)), ["XM"] = ((27, 0.13, 0.62), (27, 0.006, 0.32)),
    ["TR"] = ((262, 0.060, 0.36), (262, 0.060, 0.36)),
};
var trLines = new Dictionary<string, (double L, double C, double H)>
{
    [""] = (0.83, 0.136, 196), ["BTLF"] = (0.58, 0.239, 29), ["MAGF"] = (0.26, 0.142, 268), ["TRIF"] = (0.75, 0.157, 110),
    ["ULTF"] = (0.75, 0.0, 90), ["HTLF"] = (0.17, 0.023, 261), ["KH1F"] = (0.40, 0.001, 90),
};
const int seamWidth = 6;
double[,] ok1 = { { 0.4122214708, 0.5363325363, 0.0514459929 }, { 0.2119034982, 0.6806995451, 0.1073969566 }, { 0.0883024619, 0.2817188376, 0.6299787005 } };
double[,] ok2 = { { 0.2104542553, 0.7936177850, -0.0040720468 }, { 1.9779984951, -2.4285922050, 0.4505937099 }, { 0.0259040371, 0.7827717662, -0.8086757660 } };
var (ok1Inv, ok2Inv) = (Inverse3(ok1), Inverse3(ok2));
var roles = new Dictionary<string, Dictionary<int, bool>> // texture -> is clothes
{
    ["P_EX110.mdlx"] = new() { [0] = true, [1] = false, [2] = false, [3] = false },
    ["H_EX510.mdlx"] = new() { [0] = false, [1] = true, [2] = false },
};
foreach (var (src, r) in roles)
    Check(Directory.GetFiles(Path.Combine(data, "remastered", "obj", src)).Length == r.Count, $"{src}: its HD textures aren't the {r.Count} the world looks name");
bool[]? trLines4 = null; // the field body's Space Paranoids line texels (alpha under 255), the same for every form
foreach (var (soraId, _) in all)
    if (Name(gameRaw[soraId]).Split('_') is { Length: >= 3 } parts && parts[2] is "NM" or "XM" or "TR" or "WI")
    {
        var (world, form) = (parts[2], parts.Length > 3 ? parts[3] : "");
        var closeup = closeups.Any(p => p.Sora == soraId);
        var src = closeup ? "H_EX510.mdlx" : "P_EX110.mdlx";
        var hdDir = Path.Combine(lookDir, "remastered", "obj", twinName[soraId] + ".mdlx");
        foreach (var (n, isClothes) in roles[src])
            if (WorldLook(Path.Combine(data, "remastered", "obj", src, $"-{n}.dds"), Path.Combine(hdDir, $"-{n}.dds"), world, isClothes, form,
                    glow: !closeup) is { } trMask)
                trLines4 = trMask;
        if (!closeup) // the portrait: the .a.us folder's last texture, the prologue Roxas's face (step 3)
            WorldLook(roxFaceHd, Directory.GetFiles(Path.Combine(lookDir, "remastered", "obj", twinName[soraId] + ".a.us"))
                .OrderBy(f => int.Parse(Path.GetFileNameWithoutExtension(f)[1..])).Last(), world, false, form);
    }
if (failures > 0) return 1;
// 4b. Space Paranoids' glow (your pick 2026-12-20; F1474, F1476-F1479): Sora's layout there on Roxas, one file for every
// form. His triangles near line texels leave their opaque group for an alpha group (attr 7, as Sora's suit), and a glow
// group of the same triangles (attr 0x20000000, texture 2) lies under them: the form's gradient, Sora's -1, as -4.
if (trLines4 != null)
{
    var trTexture = WithGlowTexture(roxTexture, Bytes(ReadBar(Obj("P_EX100_TR.mdlx")), Bar.EntryType.ModelTexture));
    var (trW, trH) = Dds(Path.Combine(data, "remastered", "obj", "P_EX110.mdlx", "-0.dds"));
    var (trSrc, heaviest) = GlowModel(ReadModel(ReadBar(Obj("P_EX110.mdlx"))), trLines4, trW, trH);
    if (failures > 0) return 1;
    var soraBones = ModelCommon.GetBoneMatrices(sora.Bones);
    var trFile = WriteMdlx(ReadBar(Obj("P_EX100.mdlx")), Rebind(sora, trSrc, i => map[i], heaviest), new MemoryStream(trTexture));
    Verify("Roxas's Space Paranoids glow body", trFile, trSrc, sameWeights: false);
    Kept("Roxas's Space Paranoids glow body", trFile, trTexture);
    GlowNormals("Roxas's Space Paranoids glow body", trFile, trSrc, soraBones, heaviest);
    if (failures > 0) return 1;
    foreach (var (soraId, _) in pairs)
        if (Name(gameRaw[soraId]).Split('_') is { Length: >= 3 } trParts && trParts[2] == "TR")
        {
            File.WriteAllBytes(Path.Combine(lookDir, "obj", twinName[soraId] + ".mdlx"), InBody(trFile, Name(gameRaw[soraId])));
            var soraHd = Path.Combine(data, "remastered", "obj", Name(gameRaw[soraId]) + ".mdlx");
            var hdDir = Path.Combine(lookDir, "remastered", "obj", twinName[soraId] + ".mdlx");
            Check(Dds(Path.Combine(soraHd, "-1.dds")) == (128, 128), $"{soraHd}: its -1 isn't the 128x128 gradient"); // GS 1 of [0,1,1] (Anti's has no strips)
            Check(Directory.GetFiles(hdDir).Length == 4, $"{hdDir}: not Roxas's four HD textures");
            File.Copy(Path.Combine(soraHd, "-1.dds"), Path.Combine(hdDir, "-4.dds"), true); // after his face's two strips (Panacea's order)
            Console.WriteLine($"{twinName[soraId]}: the glow body ({trFile.Length} bytes) and {Name(gameRaw[soraId])}'s gradient as -4");
        }
}
if (failures > 0) return 1;
// 5. Pride Lands' lion (your pick 2026-12-20, look b; F1488, L2429): each lion twin is Sora's own lion file under the
// twin's name with every HD texture recoloured (the body's -0 skin and -1 eye strips, the close-up's -0 face and -1
// body), and the body's .a.us with its HUD portrait (the folder's -5, 1024x512; the others are small DXT5 ones).
foreach (var (soraId, _) in lions)
{
    var (body, twin) = (Name(gameRaw[soraId]), twinName[soraId]);
    File.Copy(Obj(body + ".mdlx"), Path.Combine(lookDir, "obj", twin + ".mdlx"), true);
    CopyHd(body + ".mdlx", lookDir, twin + ".mdlx");
    foreach (var f in Directory.GetFiles(Path.Combine(lookDir, "remastered", "obj", twin + ".mdlx")).Order())
        LionLook(f, portrait: false);
    if (soraId == lions[^1].Sora) continue; // the close-up: close-up rows load no .a. file
    File.Copy(Obj(body + ".a.us"), Path.Combine(lookDir, "obj", twin + ".a.us"), true);
    CopyHd(body + ".a.us", lookDir, twin + ".a.us");
    var face = Path.Combine(lookDir, "remastered", "obj", twin + ".a.us", "-5.dds");
    Check(File.Exists(face) && Dds(face) == (1024, 512), $"{body}.a.us: its -5 isn't the 1024x512 portrait");
    if (failures == 0) LionLook(face, portrait: true);
}
if (failures > 0) return 1;
File.WriteAllLines(Path.Combine(lookDir, "twins.txt"), all.Select(p => $"{p.Sora:X} {p.Twin:X} {Name(gameRaw[p.Sora])} {twinName[p.Sora]}"));

// 6. The players' files: each distinct file of the look once, with every name it goes by, and the twin rows (Prepare.cs keeps
// them and puts them in the mod's folder). The client's table and twins.txt are for the bench only.
var shipped = Directory.GetFiles(lookDir, "*", SearchOption.AllDirectories)
    .Select(f => Path.GetRelativePath(lookDir, f).Replace('\\', '/'))
    .Where(r => r != "00objentry.bin" && r != "twins.txt" && !r.StartsWith("client/"))
    .Order(StringComparer.Ordinal).ToList();
var sameFiles = shipped.GroupBy(r => Convert.ToHexString(SHA256.HashData(File.ReadAllBytes(Path.Combine(lookDir, r))))).ToList();
if (players != null) return players.Finish(lookDir, sameFiles.Select(g => g.ToList()).ToList());
Console.WriteLine($"{sameFiles.Count} files for {shipped.Count} names ({sameFiles.Sum(g => new FileInfo(Path.Combine(lookDir, g.First())).Length) / 1048576} MB)");
Console.WriteLine($"{pairs.Length} body twin rows (Roxas with each body's motions and effects), {closeups.Length} close-up and {lions.Length} lion " +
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
// A mesh group's part, what a scene's SeqPart shows or hides: bits 6-10 of its attributes (L2451).
HashSet<int> Parts(ModelSkeletal m) => m.Groups.Select(g => g.Header.AttributesBitfield >> 6 & 31).ToHashSet();
ModelSkeletal OnePart(ModelSkeletal m)
{
    foreach (var g in m.Groups) g.Header.AttributesBitfield &= ~(31 << 6);
    return m;
}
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
        "the close-ups' head, face root and jaw aren't where F1462 has them");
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
    Nape(sora, rox, map);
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

// Roxas's two lowest hair pieces at the back (their vertices' centre behind and not above his head joint) ride the first bone
// above Sora's head joint that his own mesh rides, the neck: on the head they sank into the collar as it nods in a run (3.35).
void Nape(ModelSkeletal sora, ModelSkeletal rox, Dictionary<int, int> map)
{
    int headR = rox.BoneData.BoneReferences[0], neck = sora.Bones[sora.BoneData.BoneReferences[0]].ParentIndex;
    var ridden = Weighted(sora);
    while (neck >= 0 && !ridden.Contains(neck)) neck = sora.Bones[neck].ParentIndex;
    var (centre, at) = (Carried(rox), ModelCommon.GetBoneMatrices(rox.Bones)[headR].Translation);
    var nape = Under(rox, headR).Where(map.ContainsKey).Where(r => centre[r].Z < at.Z && centre[r].Y <= at.Y).Order().ToList();
    Check(neck >= 0 && nape.Count == 2, $"{nape.Count} hair pieces at the nape, want 2; neck bone {neck}");
    if (neck < 0) return;
    Console.WriteLine("nape hair, off the head: " + string.Join(", ", nape.Select(r => $"{r}: {map[r]}->{neck}")));
    foreach (var r in nape) map[r] = neck;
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

// Roxas bone -> Sora bone for one skeleton pair, by step 2's rules (the close-up's body takes them too: F1460).
Dictionary<int, int> BodyMap(ModelSkeletal sora, ModelSkeletal rox)
{
    var rm = ModelCommon.GetBoneMatrices(rox.Bones);
    var sm = ModelCommon.GetBoneMatrices(sora.Bones);
    var soraWeighted = Weighted(sora).Order().ToList();
    int Skinned(int s) { while (s >= 0 && !soraWeighted.Contains(s)) s = sora.Bones[s].ParentIndex; return s; }
    int Nearest(int r) => soraWeighted.MinBy(s => Vector3.Distance(rm[r].Translation, sm[s].Translation));
    var twins = Twins(rox, sora, rm, sm);
    foreach (var side in new[] { 16, 17 }) // the left and right collar: every bone of both arms has its twin (F1428)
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
    // mesh does (L2411, F1438; your pick 2026-12-19). The waistband pieces above the hip joints (18, 33) keep their map.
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
    // A piece his own rig hangs from the spine (the shirt's front hem, F1503) never rides Sora's waist, hip or leg bones,
    // though one is nearer: they swing with each step and pulled the hem into the body (TODO 3.35).
    var below = Under(sora, hips);
    var hem = map.Keys.Where(r => !twins.ContainsKey(r) && !head.Contains(r) && below.Contains(map[r])
        && Matched(r) is var a && a >= 0 && !below.Contains(a) && Skinned(a) >= 0).Order().ToList();
    var from = hem.Select(r => map[r]).ToList();
    foreach (var r in hem) map[r] = Skinned(Matched(r));
    Console.WriteLine($"pieces hung from the spine, off Sora's waist, hip and leg bones: " + string.Join(", ", hem.Select((r, i) => $"{r}: {from[i]}->{map[r]}")));
    Nape(sora, rox, map);
    // A joint his skin rides and Sora's doesn't (the pajamas' thighs, 7 and 22) goes where his nearest skinned bone below it goes.
    foreach (var r in map.Keys.Where(r => !soraWeighted.Contains(map[r])).ToList())
        if (Under(rox, r).Where(b => b != r && map.ContainsKey(b)).OrderBy(b => Vector3.Distance(rm[b].Translation, rm[r].Translation)).ToList() is { Count: > 0 } skin)
            map[r] = map[skin[0]];
    foreach (var (r, s) in map) // every weight lands on a bone Sora's own mesh rides (F1438)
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

// The Organization coat put on Sora's skeleton: its joints rest elsewhere (F1646) and its skirt rides bones he lacks (F1557). Both
// skeletons list the same joints in their bone references, so the mesh first moves as far as those are apart (arms inward, legs
// forward), then each bone goes to the Sora bone under the same joint whose vertices sit nearest to its own. The skirt has no
// bone to go to: each vertex shares the hips, the thighs and the shins by its height and side. Vertices are changed in place.
void Dress(ModelSkeletal sora, ModelSkeletal coat, ModelSkeletal rox, Dictionary<int, int> roxMap)
{
    var (cm, sm, rm) = (ModelCommon.GetBoneMatrices(coat.Bones), ModelCommon.GetBoneMatrices(sora.Bones), ModelCommon.GetBoneMatrices(rox.Bones));
    var (cr, sr) = (coat.BoneData.BoneReferences, sora.BoneData.BoneReferences);
    const int head = 0, neck = 4, chest = 8, hips = 12, shoulder = 20, hip = 32, knee = 36, ankle = 40;
    Vector3 C(int joint) => cm[cr[joint]].Translation;
    Vector3 S(int joint) => sm[sr[joint]].Translation;
    var low = Under(coat, cr[hips]);
    bool Leg(int b) => Under(coat, b).Contains(cr[hip]) || Under(coat, b).Contains(cr[hip + 1]);
    var skirtTop = Kids(coat, low.Single(b => Kids(coat, b).Count(Leg) == 2)).Single(k => !Leg(k)); // the pelvis: both legs, and the skirt
    var skirt = Under(coat, skirtTop);
    // How far a vertex moves: between two joints, between what those two move.
    Vector3 Shift(Vector3 p, bool lower)
    {
        if (!lower)
        {
            var arm = Math.Clamp((MathF.Abs(p.X) - C(16).X) / (C(shoulder).X - C(16).X), 0, 1);
            return new(MathF.Sign(p.X) * arm * (S(shoulder).X - C(shoulder).X), 0, 0);
        }
        var stops = new[] { (C(hips).Y, Vector3.Zero), (C(hip).Y, S(hip) - C(hip)), (C(knee).Y, S(knee) - C(knee)), (C(ankle).Y, S(ankle) - C(ankle)), (0f, (S(ankle) - C(ankle)) with { Y = 0 }) };
        if (p.Y >= stops[0].Item1) return default;
        for (var i = 1; i < stops.Length; i++)
            if (p.Y >= stops[i].Item1 || i == stops.Length - 1)
            {
                var d = Vector3.Lerp(stops[i].Item2, stops[i - 1].Item2, Math.Clamp((p.Y - stops[i].Item1) / (stops[i - 1].Item1 - stops[i].Item1), 0, 1));
                return d with { X = 0 };
            }
        return default;
    }
    var soraSkinned = Weighted(sora).ToHashSet();
    int Joint(ModelSkeletal m, int b) { while (b >= 0 && !m.BoneData.BoneReferences.Contains((short)b)) b = m.Bones[b].ParentIndex; return b < 0 ? -1 : m.BoneData.BoneReferences.ToList().IndexOf((short)b); }
    var (cc, sc) = (Carried(coat), Carried(sora));
    // The hood-down coat's two strings rest pointing straight ahead, and its own motions drop them: turned to hang from their first bone.
    var strings = Weighted(coat).Where(b => Joint(coat, b) == chest && MathF.Abs(cm[b].M41) > 3 && cm[b].M43 > 4).ToHashSet();
    Vector3 Hang(Vector3 p, int b)
    {
        while (strings.Contains(coat.Bones[b].ParentIndex)) b = coat.Bones[b].ParentIndex;
        var top = cm[b].Translation;
        return new(p.X, top.Y - (p.Z - top.Z), top.Z + (p.Y - top.Y));
    }
    var to = new Dictionary<int, int>();
    foreach (var b in Weighted(coat).Where(b => !skirt.Contains(b)))
    {
        var joint = Joint(coat, b);
        var centre = cc[b] + Shift(cc[b], low.Contains(b));
        var near = soraSkinned.Where(s => Joint(sora, s) == joint).ToList();
        if (joint == head) // his hair, as on P_EX110; the hood's own pieces stay on the head
            to[b] = roxMap.Keys.Where(r => Vector3.Distance(rm[r].Translation, cm[b].Translation) < 0.05f).Select(r => roxMap[r]).FirstOrDefault(sr[head]);
        else if (strings.Contains(b) || joint == neck && centre.Y < S(neck).Y) to[b] = sr[chest]; // the hood's strings hang down over the chest
        else if (joint >= 0 && b == cr[joint] && soraSkinned.Contains(sr[joint])) to[b] = sr[joint];
        else to[b] = near.MinBy(s => Vector3.Distance(sc[s], centre));
    }
    Console.WriteLine("coat bone -> Sora's: " + string.Join(" ", to.OrderBy(p => p.Key).Select(p => $"{p.Key}->{p.Value}")));
    var skins = new[] { 0, 1 }.Select(side => (Thigh: to[cr[hip + side]], Shin: to[cr[knee + side]])).ToArray();
    foreach (var v in coat.Groups.SelectMany(g => g.Mesh.Vertices))
    {
        var first = v.BPositions[0].BoneIndex;
        var p = strings.Contains(first) ? Hang(v.Position, first) : v.Position;
        // The seat and thighs of his trousers are under the coat: they move as it does, and their back, which nothing shows, sits
        // further in, or they come through it with each step.
        var trousers = first == cr[hips] || first == cr[hip] || first == cr[hip + 1];
        var inSkirt = skirt.Contains(first) || trousers;
        if (trousers && p.Y < C(hip).Y + 3 && p.Z < C(hip).Z) p.Z = C(hip).Z + (p.Z - C(hip).Z) * 0.5f;
        var weights = v.BPositions.Where(_ => !inSkirt).Select(b => (Bone: to[b.BoneIndex], W: b.Position.W)).ToList();
        if (inSkirt)
        {
            float Ramp(float from, float to) => Math.Clamp((p.Y - from) / (to - from), 0, 1) is var t ? t * t * (3 - 2 * t) : 0;
            // The coat is open in front below the thighs: each half follows its own leg. The back is one piece, shared across.
            var side = MathF.Sign(MathF.Abs(cc[first].X) > 1 ? cc[first].X : p.X) * MathF.Max(Ramp(C(hip).Y - 10, C(knee).Y), MathF.Min(1, MathF.Abs(p.X) / 8));
            var leg = 0.95f * Ramp(C(hip).Y + 8, C(knee).Y + 5);
            var shin = Ramp(C(knee).Y + 8, C(knee).Y - 20);
            var left = p.Z > 0 ? 0.5f + side / 2 : Math.Clamp(0.5f + p.X / 24, 0, 1);
            weights.Add((to[cr[hips]], 1 - leg));
            foreach (var (skin, share) in new[] { (skins[0], left), (skins[1], 1 - left) })
                weights.AddRange([(skin.Thigh, leg * share * (1 - shin)), (skin.Shin, leg * share * shin)]);
        }
        v.Position = p + Shift(p, low.Contains(first));
        var kept = weights.GroupBy(w => w.Bone, w => w.W).Select(g => (g.Key, W: g.Sum())).Where(w => w.W >= 0.04f).OrderByDescending(w => w.W).Take(4).ToList();
        v.BPositions = kept.Select(w => new ModelCommon.BPosition(new Vector4(0, 0, 0, w.W / kept.Sum(k => k.W)), w.Key)).ToList();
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
// heaviestFirst: the heaviest bone listed first, and a normal given in world space turned into its frame (Sora's glow
// group has both, F1474).
VifCommon.VifVertex Corner(ModelCommon.UVBVertex v, Matrix4x4[] bones, Func<int, int> toSora, bool heaviestFirst = false)
{
    var c = new VifCommon.VifVertex
    {
        AbsolutePosition = v.Position, UvCoord = new VifCommon.UVCoord((short)v.U, (short)v.V), Color = v.Color, Normal = v.Normal
    };
    var weights = v.BPositions.GroupBy(b => toSora(b.BoneIndex), b => b.Position.W);
    if (heaviestFirst)
    {
        weights = weights.OrderByDescending(w => w.Sum()).ToList(); // stable: ties keep their order
        if (v.Normal != null)
        {
            Matrix4x4.Invert(bones[weights.First().Key], out var inv);
            var n = Vector3.Normalize(Vector3.TransformNormal(new Vector3(v.Normal.X, v.Normal.Y, v.Normal.Z), inv));
            c.Normal = new VifCommon.VertexNormal(n.X, n.Y, n.Z);
        }
    }
    foreach (var w in weights)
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
// The groups in heaviest take Corner's heaviestFirst.
ModelSkeletal Rebind(ModelSkeletal soraModel, ModelSkeletal src, Func<int, int> toSora, ISet<int>? heaviest = null)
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
    foreach (var (g, gi) in src.Groups.Select((g, gi) => (g, gi)))
    {
        var mesh = new VifMesh();
        var heavy = heaviest?.Contains(gi) == true;
        foreach (var t in g.Mesh.Triangles) // one vertex object per corner: VifFace writes its draw flag into the vertex
            mesh.Faces.Add(new VifCommon.VifFace(Corner(g.Mesh.Vertices[t[0]], bones, toSora, heavy),
                Corner(g.Mesh.Vertices[t[1]], bones, toSora, heavy), Corner(g.Mesh.Vertices[t[2]], bones, toSora, heavy)));
        var group = VifProcessor.getSkeletalGroup(Pack(mesh), 0, address);
        group.Header.AttributesBitfield = g.Header.AttributesBitfield; // the packer leaves these zero (L2404)
        group.Header.TextureIndex = g.Header.TextureIndex;
        group.Header.Alternative = g.Header.Alternative;
        model.Groups.Add(group);
        address += VifProcessor.getGroupSize(group);
        VifProcessor.NextMeshOptions();
    }
    return model;
}

// Sora's file with the new model entry (and texture entry, if given); his collision stays.
byte[] WriteMdlx(Bar bar, ModelSkeletal model, Stream? texture)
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
// The nearest point to p on a triangle, as shares of its corners.
static Vector3 Nearest(Vector3 p, Vector3 a, Vector3 b, Vector3 c)
{
    var (ab, ac) = (b - a, c - a);
    var (d1, d2, d3, d4, d5, d6) = (Vector3.Dot(ab, p - a), Vector3.Dot(ac, p - a), Vector3.Dot(ab, p - b), Vector3.Dot(ac, p - b), Vector3.Dot(ab, p - c), Vector3.Dot(ac, p - c));
    if (d1 <= 0 && d2 <= 0) return Vector3.UnitX;
    if (d3 >= 0 && d4 <= d3) return Vector3.UnitY;
    if (d6 >= 0 && d5 <= d6) return Vector3.UnitZ;
    var (va, vb, vc) = (d3 * d6 - d5 * d4, d5 * d2 - d1 * d6, d1 * d4 - d3 * d2);
    if (vc <= 0 && d1 >= 0 && d3 <= 0) return new(1 - d1 / (d1 - d3), d1 / (d1 - d3), 0);
    if (vb <= 0 && d2 >= 0 && d6 <= 0) return new(1 - d2 / (d2 - d6), 0, d2 / (d2 - d6));
    if (va <= 0 && d4 >= d3 && d5 >= d6) return new(0, 1 - (d4 - d3) / (d4 - d3 + d5 - d6), (d4 - d3) / (d4 - d3 + d5 - d6));
    return new Vector3(va, vb, vc) / (va + vb + vc);
}

// Whether a line from p along d meets the triangle.
static bool Hits(Vector3 p, Vector3 d, Vector3 a, Vector3 b, Vector3 c)
{
    var (e1, e2, f) = (b - a, c - a, p - d * 0.5f - a);
    var q = Vector3.Cross(d, e2);
    var det = Vector3.Dot(e1, q);
    if (MathF.Abs(det) < 1e-6f) return false;
    var (u, v, t) = (Vector3.Dot(f, q) / det, Vector3.Dot(d, Vector3.Cross(f, e1)) / det, Vector3.Dot(e2, Vector3.Cross(f, e1)) / det);
    return u >= 0 && v >= 0 && u + v <= 1 && t > 0;
}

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

// A twin in its body's own file: the twin's model and texture entries, every other entry the body's (Wisdom's and Limit
// Form's script, type 3; Anti's collision): in the base file they lost them (Wisdom shot nothing and did no damage).
byte[] InBody(byte[] twinFile, string body)
{
    var (bar, twin) = (ReadBar(Obj(body + ".mdlx")), Bar.Read(new MemoryStream(twinFile)));
    foreach (var type in new[] { Bar.EntryType.Model, Bar.EntryType.ModelTexture })
        Entry(bar, type).Stream = new MemoryStream(Bytes(twin, type));
    foreach (var e in bar) e.Stream.Position = 0;
    var file = new MemoryStream();
    Bar.Write(file, bar);
    return file.ToArray();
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

// Every HD texture in hdDir with its colours times by. The game's are DXT5, whose 5-bit steps are too coarse this near black, so
// they're written plain 32-bit, with the header of P_EX110's, which the game loads.
void Darken(string hdDir, double by)
{
    foreach (var file in Directory.GetFiles(hdDir))
    {
        var raw = File.ReadAllBytes(file);
        var (h, w) = (BitConverter.ToInt32(raw, 12), BitConverter.ToInt32(raw, 16));
        Check(Encoding.ASCII.GetString(raw, 84, 4) == "DXT5" && raw.Length == 128 + w * h, $"{file} isn't a DXT5 texture without mips");
        if (failures > 0) return;
        var output = new byte[128 + w * h * 4];
        File.ReadAllBytes(Path.Combine(data, "remastered", "obj", "P_EX110.mdlx", "-0.dds")).AsSpan(0, 128).CopyTo(output);
        BitConverter.TryWriteBytes(output.AsSpan(12), h);
        BitConverter.TryWriteBytes(output.AsSpan(16), w);
        BitConverter.TryWriteBytes(output.AsSpan(20), w * 4);
        for (var block = 0; block < w * h / 16; block++)
        {
            var at = 128 + block * 16;
            var alpha = BitConverter.ToUInt64(raw, at);
            Check((alpha & 0xFFFF) == 0xFFFF || (alpha & 0xFF) == 0xFF && alpha >> 16 == 0, $"{file}: see-through at block {block}"); // read as opaque
            if (failures > 0) return;
            double[] Rgb(int c) => [(c >> 11) * 255 / 31.0, (c >> 5 & 63) * 255 / 63.0, (c & 31) * 255 / 31.0];
            var (a, b) = (Rgb(BitConverter.ToUInt16(raw, at + 8)), Rgb(BitConverter.ToUInt16(raw, at + 10)));
            var picks = BitConverter.ToUInt32(raw, at + 12);
            for (var i = 0; i < 16; i++)
            {
                var t = (picks >> i * 2 & 3) switch { 0 => 0, 1 => 1, 2 => 1 / 3.0, _ => 2 / 3.0 };
                var to = 128 + ((block / (w / 4) * 4 + i / 4) * w + block % (w / 4) * 4 + i % 4) * 4;
                for (var ch = 0; ch < 3; ch++) output[to + 2 - ch] = (byte)((a[ch] + (b[ch] - a[ch]) * t) * by + 0.5);
                output[to + 3] = 255;
            }
        }
        File.WriteAllBytes(file, output);
    }
    Console.WriteLine($"{Path.GetFileName(hdDir)}: {Directory.GetFiles(hdDir).Length} HD textures' colours x{by}");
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

// Step 4: src's HD texture in the world's look, written to dst (alpha kept). One conversion per colour; then, for
// Space Paranoids' clothes, the seam pass: every clothes piece's edge (small holes closed first), seamWidth texels wide,
// takes the form's line colour. Maths in OKLCH as the prototype that made your preview (parity checked once).
// glow: a field body (its Space Paranoids clothes' lines turn see-through over the glow group, 4b); returns their
// line texels (alpha under 255) then, else null.
bool[]? WorldLook(string srcPath, string dst, string world, bool isClothes, string form, bool glow = false)
{
    var raw = File.ReadAllBytes(srcPath);
    var (w, h) = (BitConverter.ToInt32(raw, 16), BitConverter.ToInt32(raw, 12));
    Check(BitConverter.ToInt32(raw, 88) == 32 && raw.Length == 128 + w * h * 4, $"{srcPath} isn't plain 32-bit");
    if (failures > 0) return null;
    var output = (byte[])raw.Clone();
    var cache = new Dictionary<int, (int Bgr, bool Cloth, double Line)>();
    var seams = world == "TR" && isClothes;
    var cloth = new bool[w * h];
    var line = new double[w * h];
    for (var i = 0; i < w * h; i++)
    {
        var at = 128 + i * 4;
        var key = raw[at] | raw[at + 1] << 8 | raw[at + 2] << 16;
        if (!cache.TryGetValue(key, out var c)) cache[key] = c = Look(raw[at + 2], raw[at + 1], raw[at], world, isClothes, form);
        (output[at], output[at + 1], output[at + 2]) = ((byte)c.Bgr, (byte)(c.Bgr >> 8), (byte)(c.Bgr >> 16));
        (cloth[i], line[i]) = (c.Cloth, c.Line);
    }
    var seamCount = 0;
    if (seams)
    {
        var solid = Erode(Dilate(cloth, w, h, 3), w, h, 3);
        var inner = Erode(solid, w, h, seamWidth);
        var t = trLines[form];
        var colour = Bgr(t.L, t.C, t.H);
        for (var i = 0; i < w * h; i++)
            if (solid[i] && !inner[i] && cloth[i])
            {
                (output[128 + i * 4], output[129 + i * 4], output[130 + i * 4]) = ((byte)colour, (byte)(colour >> 8), (byte)(colour >> 16));
                line[i] = 1;
                seamCount++;
            }
        Check(seamCount > 0, $"{dst}: no seam pixels");
    }
    bool[]? mask = null;
    if (seams && glow) // 255 draws opaque in loose files (F1477): the lines' weight takes it down to 0
    {
        mask = new bool[w * h];
        for (var i = 0; i < w * h; i++)
        {
            output[131 + i * 4] = (byte)Math.Min(raw[131 + i * 4], (int)Math.Round(255 * (1 - line[i])));
            mask[i] = output[131 + i * 4] < 255;
        }
        Check(mask.Any(x => x), $"{dst}: no line texels");
    }
    if (world == "WI")
        Check(Enumerable.Range(0, w * h).All(i => Math.Max(Math.Abs(output[128 + i * 4] - output[129 + i * 4]), Math.Abs(output[129 + i * 4] - output[130 + i * 4])) <= 1),
            $"{dst}: Timeless River's texture isn't grey");
    File.WriteAllBytes(dst, output);
    Console.WriteLine($"{Path.GetFileName(Path.GetDirectoryName(dst))}/{Path.GetFileName(dst)}: {world}{(form == "" ? "" : " " + form)} look" +
                      $"{(isClothes ? ", clothes" : "")}{(seams ? $", {seamCount} seam pixels" : "")}{(mask != null ? $", {mask.Count(x => x)} line texels see-through" : "")}");
    return mask;
}

// Roxas's texture entry with a third GS texture, Sora's Space Paranoids gradient one (his GS 1: on the face picture,
// F1472) on his GS 2's palette slot, 0x3A08: the game finds a GS texture's HD by that slot (F1480). One 0xA0 GS info
// and an offset-data byte; the pictures, palette and footer move down 0x80.
// Each face animation (TEXA) block's first short takes the new count (L2420).
// shortcut: its PS2 pixels are Roxas's face and its palette slot likely lies past his 992 colours (rows 16-31 of the
// 64-wide CLUT), so it draws right only with its HD (-4), which every twin ships; write its PS2 gradient if a non-HD
// path ever shows.
byte[] WithGlowTexture(byte[] rox, byte[] sora)
{
    int I(byte[] b, int at) => BitConverter.ToInt32(b, at);
    const int gsAt = 0x1E0, shift = 0x80;
    Check(I(rox, 8) == 2 && I(rox, 12) == 2 && I(rox, 16) == 0x24 && rox[0x24] == 0 && rox[0x25] == 1 && I(rox, 24) == gsAt
          && I(rox, 28) == 0x380 && !rox.AsSpan(gsAt + 2 * 0xA0, 0x380 - gsAt - 2 * 0xA0).ContainsAnyExcept((byte)0)
          && I(sora, 12) == 3 && sora[0x24] == 0 && sora[0x25] == 1 && sora[0x26] == 1 && I(sora, 24) == gsAt,
        "the texture entries aren't laid out as F1472 reads them");
    var gradient = sora.AsSpan(gsAt + 0xA0, 0xA0).ToArray();
    var tex0 = BitConverter.ToUInt64(gradient, 0x70);
    Check(tex0 == BitConverter.ToUInt64(rox, gsAt + 0xA0 + 0x70) && (tex0 >> 37 & 0x3FFF) == 0x3A04,
        "Sora's gradient GS isn't on a picture like Roxas's face, palette 0x3A04");
    if (failures > 0) return rox;
    BitConverter.TryWriteBytes(gradient.AsSpan(0x70), tex0 & ~(0x3FFFUL << 37) | 0x3A08UL << 37);
    var output = new byte[rox.Length + shift];
    rox.AsSpan(0, gsAt + 2 * 0xA0).CopyTo(output);
    gradient.CopyTo(output, gsAt + 2 * 0xA0);
    rox.AsSpan(0x380).CopyTo(output.AsSpan(0x380 + shift));
    (output[12], output[0x26]) = (3, 1);
    foreach (var at in new[] { 28, 32 }.Concat(Enumerable.Range(0, I(rox, 8) + 1).Select(k => I(rox, 20) + k * 0x90 + 0x74)))
        BitConverter.TryWriteBytes(output.AsSpan(at), I(rox, at) + shift); // picture and palette offsets, each transfer's data
    for (var at = I(output, 32) + I(output, 4) * 4; at + 8 <= output.Length && !output.AsSpan(at, 4).SequenceEqual("_KN5"u8); at += 8 + I(output, at + 4))
        if (output.AsSpan(at, 4).SequenceEqual("TEXA"u8)) // the footer's blocks: tag, size, data
        {
            Check(BitConverter.ToUInt16(output, at + 8) == 2, "a face animation block doesn't count Roxas's two textures");
            BitConverter.TryWriteBytes(output.AsSpan(at + 8), (ushort)3);
        }
    var (back, before) = (ModelTexture.Read(new MemoryStream(output)), ModelTexture.Read(new MemoryStream(rox)));
    Check(back.Images.Count == 3 && back.TextureFooterData.TextureAnimationList.Count == before.TextureFooterData.TextureAnimationList.Count
          && back.TextureFooterData.TextureAnimationList.All(t => t.Unk1 == 3), "the texture entry with the gradient doesn't read back");
    return output;
}

// Roxas's model with Space Paranoids' groups (4b): every texture-0 triangle within 2 texels of a line texel (the
// filtering's reach) moves to a new alpha group (one in an alpha group already stays), and a glow group of the same
// triangles goes before it: each corner's
// smooth normal (its place's triangles facing its own way, UV seams joined: two-sided pieces' sheets stay apart) and a
// quarter of its UVs, as Sora's (F1474). Returns the model and the groups whose corners list the heaviest bone first:
// those over a glow corner (same order, same place).
(ModelSkeletal, HashSet<int>) GlowModel(ModelSkeletal src, bool[] lines, int w, int h)
{
    var heaviest = new HashSet<int>();
    var near = Dilate(lines, w, h, 2);
    (float, float, float) Place(Vector3 p) => (MathF.Round(p.X, 2), MathF.Round(p.Y, 2), MathF.Round(p.Z, 2));
    Vector3 Face(ModelSkeletal.SkeletalMesh m, List<int> t) =>
        Vector3.Cross(m.Vertices[t[1]].Position - m.Vertices[t[0]].Position, m.Vertices[t[2]].Position - m.Vertices[t[0]].Position);
    var faces = new Dictionary<(float, float, float), List<Vector3>>();
    foreach (var g in src.Groups)
        foreach (var t in g.Mesh.Triangles)
            foreach (var k in t)
                (faces.TryGetValue(Place(g.Mesh.Vertices[k].Position), out var l) ? l : faces[Place(g.Mesh.Vertices[k].Position)] = new()).Add(Face(g.Mesh, t));
    var (glow, alpha) = (new ModelSkeletal.SkeletalMesh(), new ModelSkeletal.SkeletalMesh());
    foreach (var (g, gi) in src.Groups.Select((g, gi) => (g, gi)).Where(x => x.g.Header.TextureIndex == 0))
    {
        var (kept, before) = (new List<List<int>>(), glow.Triangles.Count);
        foreach (var t in g.Mesh.Triangles)
        {
            var uv = t.Select(k => new Vector2(g.Mesh.Vertices[k].U / 4096f * w, g.Mesh.Vertices[k].V / 4096f * h)).ToArray();
            Check(uv.All(q => q.X >= 0 && q.X <= w && q.Y >= 0 && q.Y <= h), $"group {gi}: a triangle's UVs leave the texture (no wrap here)");
            if (!Touches(uv, near, w, h) || g.Header.Alpha) kept.Add(t);
            if (!Touches(uv, near, w, h)) continue;
            if (g.Header.Alpha) heaviest.Add(gi);
            var own = Face(g.Mesh, t);
            foreach (var k in t)
            {
                var v = g.Mesh.Vertices[k];
                var n = faces[Place(v.Position)].Where(f => Vector3.Dot(f, own) > 0).Aggregate(Vector3.Zero, (a, f) => a + f);
                n = Vector3.Normalize(n != Vector3.Zero ? n : own != Vector3.Zero ? own : Vector3.UnitY); // a flat triangle: any
                Check(float.IsFinite(n.X + n.Y + n.Z), $"group {gi}: a corner without a normal");
                if (!g.Header.Alpha) alpha.Vertices.Add(v);
                glow.Vertices.Add(new ModelCommon.UVBVertex(v.BPositions, MathF.Floor(v.U / 4), MathF.Floor(v.V / 4), v.Position, v.Color,
                    new VifCommon.VertexNormal(n.X, n.Y, n.Z)));
            }
            var (a, b) = (alpha.Vertices.Count - 3, glow.Vertices.Count - 3);
            glow.Triangles.Add(new() { b, b + 1, b + 2 });
            if (!g.Header.Alpha) alpha.Triangles.Add(new() { a, a + 1, a + 2 });
        }
        Console.WriteLine($"  group {gi} (attr 0x{g.Header.AttributesBitfield:X}): {glow.Triangles.Count - before} of {g.Mesh.Triangles.Count} triangles carry lines" +
                          (g.Header.Alpha ? " (an alpha group: they stay, with a glow under them)" : ""));
        g.Mesh.Triangles = kept;
    }
    Check(glow.Triangles.Count > 0, "no triangle carries lines");
    src.Groups.Add(new() { Header = new() { AttributesBitfield = 0x20000000, TextureIndex = 2 }, Mesh = glow });
    src.Groups.Add(new() { Header = new() { AttributesBitfield = 7, TextureIndex = 0 }, Mesh = alpha });
    src.TextureCount = 3;
    heaviest.UnionWith(new[] { src.Groups.Count - 2, src.Groups.Count - 1 });
    return (src, heaviest);
}

// A texel of mask within one texel of triangle t (texel units): a small triangle covers no texel centre.
bool Touches(Vector2[] t, bool[] mask, int w, int h)
{
    float Side(Vector2 a, Vector2 b, Vector2 c) => (b.X - a.X) * (c.Y - a.Y) - (b.Y - a.Y) * (c.X - a.X);
    float Segment(Vector2 p, Vector2 a, Vector2 b)
    {
        var ab = b - a;
        return Vector2.Distance(p, a + Math.Clamp(Vector2.Dot(p - a, ab) / Math.Max(ab.LengthSquared(), 1e-9f), 0, 1) * ab);
    }
    for (var y = Math.Max((int)MathF.Floor(t.Min(q => q.Y)) - 1, 0); y <= Math.Min((int)MathF.Ceiling(t.Max(q => q.Y)) + 1, h - 1); y++)
        for (var x = Math.Max((int)MathF.Floor(t.Min(q => q.X)) - 1, 0); x <= Math.Min((int)MathF.Ceiling(t.Max(q => q.X)) + 1, w - 1); x++)
        {
            if (!mask[y * w + x]) continue;
            var p = new Vector2(x + 0.5f, y + 0.5f);
            var (d0, d1, d2) = (Side(t[0], t[1], p), Side(t[1], t[2], p), Side(t[2], t[0], p));
            if ((d0 >= 0 && d1 >= 0 && d2 >= 0) || (d0 <= 0 && d1 <= 0 && d2 <= 0)
                || Math.Min(Segment(p, t[0], t[1]), Math.Min(Segment(p, t[1], t[2]), Segment(p, t[2], t[0]))) <= 1) return true;
        }
    return false;
}

// Read back: the heaviest groups list each corner's heaviest bone first, and the glow's (the last but one) normals are
// its place's smooth normal in that bone's frame (F1474).
void GlowNormals(string name, byte[] file, ModelSkeletal src, Matrix4x4[] bones, ISet<int> heaviest)
{
    var back = ReadModel(Bar.Read(new MemoryStream(file)));
    var gi = back.Groups.Count - 2;
    var world = src.Groups[gi].Mesh.Vertices.Select(v => (v.Position, N: new Vector3(v.Normal.X, v.Normal.Y, v.Normal.Z))).ToList();
    var (order, bad) = (0, 0);
    foreach (var v in heaviest.SelectMany(k => back.Groups[k].Mesh.Vertices))
        if (v.BPositions[0].Position.W < v.BPositions.Max(b => b.Position.W) - 1e-4f) order++;
    foreach (var v in back.Groups[gi].Mesh.Vertices)
    {
        Matrix4x4.Invert(bones[v.BPositions[0].BoneIndex], out var inv);
        var got = v.Normal == null ? Vector3.Zero : Vector3.Normalize(new Vector3(v.Normal.X, v.Normal.Y, v.Normal.Z));
        if (!world.Any(x => Vector3.Distance(x.Position, v.Position) < 0.02f // a place's sheets: any of its normals
                            && Vector3.Dot(Vector3.Normalize(Vector3.TransformNormal(x.N, inv)), got) >= 0.99f)) bad++;
    }
    Check(order == 0 && bad == 0, $"{name}: {order} corners not heaviest bone first, {bad} glow normals off");
    Console.WriteLine($"{name}: glow group {gi}, {back.Groups[gi].Mesh.Triangles.Count} triangles, heaviest bone first and normals in its frame " +
                      $"{(order == 0 && bad == 0 ? "PASS" : "FAIL")}");
}

// Step 5: the lion's HD texture at path in look b, in place (alpha kept): his mane (its own colour, measured apart in
// the portrait, where mane and fur share a hue and chroma tells them apart) moves to Roxas's hair (P_EX110 -1: OKLCH L
// .556, C .107, h 67); his fur turns paler and greyer (lightness x1.2, chroma x0.45). Masks as the prototype that made
// your preview.
void LionLook(string path, bool portrait)
{
    var raw = File.ReadAllBytes(path);
    var (w, h) = (BitConverter.ToInt32(raw, 16), BitConverter.ToInt32(raw, 12));
    Check(BitConverter.ToInt32(raw, 88) == 32 && raw.Length == 128 + w * h * 4, $"{path} isn't plain 32-bit");
    if (failures > 0) return;
    var output = (byte[])raw.Clone();
    var cache = new Dictionary<int, int>();
    var touched = 0;
    for (var i = 0; i < w * h; i++)
    {
        var at = 128 + i * 4;
        var key = raw[at] | raw[at + 1] << 8 | raw[at + 2] << 16;
        if (!cache.TryGetValue(key, out var bgr)) cache[key] = bgr = Lion(raw[at + 2], raw[at + 1], raw[at], portrait);
        (output[at], output[at + 1], output[at + 2]) = ((byte)bgr, (byte)(bgr >> 8), (byte)(bgr >> 16));
        touched += bgr != key ? 1 : 0;
    }
    File.WriteAllBytes(path, output);
    Console.WriteLine($"{Path.GetFileName(Path.GetDirectoryName(path))}/{Path.GetFileName(path)}: lion look b{(portrait ? " (portrait)" : "")}, {touched} of {w * h} pixels changed");
}

int Lion(int r, int g, int b, bool portrait)
{
    var (L, C, H) = Lch(r, g, b);
    var (ml, mc, mh) = portrait ? (0.405, 0.074, 28.0) : (0.415, 0.069, 59.0);
    var mane = portrait
        ? Ease(C, 0.05, 0.062) * (1 - Ease(C, 0.105, 0.125)) * (1 - Ease(HueDist(H, mh), 14, 24)) * Ease(L, 0.27, 0.31)
        : Ease(C, 0.045, 0.06) * (1 - Ease(HueDist(H, 62), 14, 24)) * (1 - Ease(C, 0.14, 0.18));
    var fur = (1 - mane) * Ease(C, 0.010, 0.016) * (1 - Ease(C, 0.05, 0.07)) * Ease(L, 0.14, 0.2)
              * (1 - Ease(L, portrait ? 0.66 : 0.56, portrait ? 0.72 : 0.63)) * (1 - Ease(HueDist(H, 24), 35, 50));
    var (L2, C2, H2) = (L + (Math.Clamp(L * 0.556 / ml, 0, 0.95) - L) * mane, C + (C * 0.107 / mc - C) * mane, H + (67 - mh) * mane);
    return Bgr(L2 + (L * 1.2 - L) * fur, C2 + (C * 0.45 - C) * fur, H2);
}

(int Bgr, bool Cloth, double Line) Look(int r, int g, int b, string world, bool isClothes, string form)
{
    var (L, C, H) = Lch(r, g, b);
    double L2 = L, C2 = C, H2 = H, g2 = 0;
    if (world == "WI") C2 = 0;
    else if (world is "NM" or "XM")
    {
        var warm = 1 - Ease(HueDist(H, 60), 50, 70); // skin, hair, lips (the eyes stay)
        (L2, C2) = (L * (1 - 0.05 * warm), C * (1 - 0.5 * warm));
        if (isClothes) (L2, C2, H2) = WorldClothes(world, L, C, H, L2, C2, H2);
    }
    else
    {
        (C2, H2) = (C * 0.23, 230);
        if (isClothes)
        {
            (L2, C2, H2) = WorldClothes(world, L, C, H, L2, C2, H2);
            // his whites (chroma about 0; the jacket's highlights have 0.015 and up) and his reds
            g2 = Math.Max(Ease(L, 0.55, 0.65) * (1 - Ease(C, 0.004, 0.008)), Ease(C, 0.08, 0.11) * (1 - Ease(HueDist(H, 25), 25, 40)));
            var t = trLines[form];
            (L2, C2, H2) = (L2 * (1 - g2) + t.L * Math.Clamp(L / 0.92, 0.85, 1.08) * g2, C2 * (1 - g2) + t.C * g2, MixHue(H2, t.H, g2));
        }
    }
    return (Bgr(L2, C2, H2), ClothMask(L, C, H) > 0.5, g2);
}

// Jacket and trousers apart by hue (trousers 75-79, jacket 101-107), each blended toward the world's tint for it.
(double, double, double) WorldClothes(string world, double L, double C, double H, double L2, double C2, double H2)
{
    var (m, up) = (ClothMask(L, C, H), Ease(H, 86, 94));
    foreach (var (wt, t) in new[] { (m * up, worldTints[world].Jacket), (m * (1 - up), worldTints[world].Trousers) })
        (L2, C2, H2) = (L2 * (1 - wt) + L * t.Light * wt, C2 * (1 - wt) + t.Chroma * Math.Clamp(C / 0.056, 0.55, 1.15) * wt, MixHue(H2, t.Hue, wt));
    return (L2, C2, H2);
}

double ClothMask(double L, double C, double H) => // as the Drive Form tints (F1467)
    Ease(L, 0.36, 0.48) * Ease(C, 0.020, 0.028) * (1 - Ease(C, 0.09, 0.12)) * (1 - Ease(HueDist(H, 92), 28, 42));
double Ease(double x, double a, double b) { var u = Math.Clamp((x - a) / (b - a), 0, 1); return u * u * (3 - 2 * u); }
double Mod360(double x) => x - 360 * Math.Floor(x / 360);
double HueDist(double h, double c) => Math.Abs(Mod360(h - c + 180) - 180);
double MixHue(double a, double b, double wt) => Mod360(a + (Mod360(b - a + 180) - 180) * wt);

(double L, double C, double H) Lch(int r, int g, int b)
{
    static double Lin(int c) { var x = c / 255.0; return x <= 0.04045 ? x / 12.92 : Math.Pow((x + 0.055) / 1.055, 2.4); }
    var (lr, lg, lb) = (Lin(r), Lin(g), Lin(b));
    var (l, m, s) = (Math.Cbrt(ok1[0, 0] * lr + ok1[0, 1] * lg + ok1[0, 2] * lb), Math.Cbrt(ok1[1, 0] * lr + ok1[1, 1] * lg + ok1[1, 2] * lb),
                     Math.Cbrt(ok1[2, 0] * lr + ok1[2, 1] * lg + ok1[2, 2] * lb));
    var (L, A, B) = (ok2[0, 0] * l + ok2[0, 1] * m + ok2[0, 2] * s, ok2[1, 0] * l + ok2[1, 1] * m + ok2[1, 2] * s, ok2[2, 0] * l + ok2[2, 1] * m + ok2[2, 2] * s);
    return (L, Math.Sqrt(A * A + B * B), Mod360(Math.Atan2(B, A) * 180 / Math.PI));
}

// OKLCH -> B | G << 8 | R << 16, through the two matrices' exact inverses; rounds half to even (as numpy).
int Bgr(double L, double C, double H)
{
    var (A, B) = (C * Math.Cos(H * Math.PI / 180), C * Math.Sin(H * Math.PI / 180));
    var lms = new double[3];
    for (var k = 0; k < 3; k++) lms[k] = Math.Pow(ok2Inv[k, 0] * L + ok2Inv[k, 1] * A + ok2Inv[k, 2] * B, 3);
    int Ch(int k)
    {
        var x = Math.Clamp(ok1Inv[k, 0] * lms[0] + ok1Inv[k, 1] * lms[1] + ok1Inv[k, 2] * lms[2], 0, 1);
        return (int)Math.Round((x <= 0.0031308 ? x * 12.92 : 1.055 * Math.Pow(x, 1 / 2.4) - 0.055) * 255);
    }
    return Ch(2) | Ch(1) << 8 | Ch(0) << 16;
}

double[,] Inverse3(double[,] a)
{
    double Co(int r, int c) => a[(r + 1) % 3, (c + 1) % 3] * a[(r + 2) % 3, (c + 2) % 3] - a[(r + 1) % 3, (c + 2) % 3] * a[(r + 2) % 3, (c + 1) % 3];
    var det = a[0, 0] * Co(0, 0) + a[0, 1] * Co(0, 1) + a[0, 2] * Co(0, 2);
    var inv = new double[3, 3];
    for (var r = 0; r < 3; r++)
        for (var c = 0; c < 3; c++) inv[r, c] = Co(c, r) / det;
    return inv;
}

bool[] Dilate(bool[] m, int w, int h, int k) // the pixel and its four neighbours; outside the image counts as false
{
    for (var n = 0; n < k; n++)
    {
        var o = new bool[m.Length];
        for (var y = 0; y < h; y++)
            for (var x = 0; x < w; x++)
            {
                var i = y * w + x;
                o[i] = m[i] || (x > 0 && m[i - 1]) || (x < w - 1 && m[i + 1]) || (y > 0 && m[i - w]) || (y < h - 1 && m[i + w]);
            }
        m = o;
    }
    return m;
}

bool[] Erode(bool[] m, int w, int h, int k) => Dilate(m.Select(v => !v).ToArray(), w, h, k).Select(v => !v).ToArray();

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
