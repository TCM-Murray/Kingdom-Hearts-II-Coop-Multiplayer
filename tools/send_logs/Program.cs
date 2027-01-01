// Zips the logs of the last 24 hours (or the newest one) and prepare.log, cleaned: Steam names and IDs, the Windows user and PC
// name and IP addresses become <player 1>, <Steam ID 1>, <user>, <PC>, <address 1>. The same number is the same player or PC in every
// file of one zip. The logs themselves are only read.
//   dotnet SendLogs.dll <OpenKH's mod folder> [<folder for the zip>]
// A self-check on made-up lines comes first: if a rule doesn't work, nothing is zipped.
using System.IO.Compression;
using System.Text;
using System.Text.RegularExpressions;

var cleaner = new Cleaner(Environment.UserName, Environment.MachineName);
if (Cleaner.SelfCheck() is { } wrong) { Console.WriteLine($"No zip made: the check of the cleaning failed ({wrong})."); return 1; }
var logs = Path.Combine(args[0], "kh2", "dll");
var found = Directory.Exists(logs) ? new DirectoryInfo(logs).GetFiles("kh2coop_*.log").OrderByDescending(f => f.LastWriteTime).ToList() : [];
if (found.Count == 0) { Console.WriteLine($"No kh2coop_*.log found in \"{Path.GetFullPath(logs)}\". A Build in Mods Manager deletes them."); return 1; }
var send = found.Where((f, i) => i == 0 || f.LastWriteTime > DateTime.Now.AddDays(-1)).ToList();
var prepare = new FileInfo(Path.Combine(args[0], "kh2coop_files", "prepare.log"));
if (prepare.Exists) send.Add(prepare);

var desktop = args.Length > 1 ? args[1] : Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);
var zip = Path.Combine(Directory.Exists(desktop) ? desktop : logs, $"kh2coop-logs-{DateTime.Now:yyyy-MM-dd_HHmmss}.zip");
using (var archive = ZipFile.Open(zip, ZipArchiveMode.Create))
    foreach (var f in send)
    {
        // Latin-1 keeps every byte as it is. The game may still be writing its log.
        using var from = new StreamReader(new FileStream(f.FullName, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete), Encoding.Latin1, false);
        using var to = new StreamWriter(archive.CreateEntry(f.Name).Open(), Encoding.Latin1);
        while (from.ReadLine() is { } line) to.Write(cleaner.Clean(line) + "\r\n");
    }
Console.WriteLine($"Your logs, without names, Steam IDs or addresses, are in this zip (files: {send.Count}):\n\"{zip}\"");
if (args.Length < 2) System.Diagnostics.Process.Start("explorer.exe", $"/select,\"{zip}\"");
return 0;

class Cleaner(string user, string pc)
{
    readonly Dictionary<string, int> ids = [], addresses = [];

    // Every line of ours that names a player (steam_link.cpp) has the name right before '(<Steam ID>)' or ' ignored:'.
    static readonly Regex Named = new(@"(steam link: (?:the Steam connection to |Join Game: connecting to |ready as )?).*( \((?:Steam ID )?)(7656119\d{10})\)");
    static readonly Regex Ignored = new(@"(steam link: Join Game on ).*( ignored:)");
    static readonly Regex Peer = new(@"(PEER must be .* got "").*("")");
    static readonly Regex Id = new(@"7656119\d{10}");
    static readonly Regex Account = new(@"(?i)(userdata[\\/])\d+");
    static readonly Regex Folder = new(@"(?i)([\\/](?:Users|Documents and Settings)[\\/])[^\\/""]+");
    static readonly Regex Address = new(@"(?<![\d.])(?!127\.0\.0\.1\b|0\.0\.0\.0\b)(?:(?:25[0-5]|2[0-4]\d|1?\d?\d)\.){3}(?:25[0-5]|2[0-4]\d|1?\d?\d)(?![\d.])");

    static int Number(Dictionary<string, int> of, string what) => of.TryGetValue(what, out var n) ? n : of[what] = of.Count + 1;

    // The user and PC name only inside a path: elsewhere 'Sora' or 'Host' as a user name would take the log's own words.
    // A short one only as a whole word: 'al' is in 'final' too.
    static string InPath(string line, string name, string with)
    {
        if (name.Length < 2 || !line.Contains(name, StringComparison.OrdinalIgnoreCase)) return line;
        var word = name.Length < 5 ? $@"(?<![A-Za-z0-9]){Regex.Escape(name)}(?![A-Za-z0-9])" : Regex.Escape(name);
        return Regex.Replace(line, @"(?<=[\\/][^\\/""]*)" + word, with, RegexOptions.IgnoreCase);
    }

    public string Clean(string line)
    {
        if (line.Contains("steam link: "))
        {
            line = Named.Replace(line, m => $"{m.Groups[1]}<player {Number(ids, m.Groups[3].Value)}>{m.Groups[2]}{m.Groups[3]})");
            line = Ignored.Replace(line, "$1<player>$2");
        }
        if (line.Contains("PEER must be")) line = Peer.Replace(line, "$1<what the file says>$2");
        if (line.Contains("7656119")) line = Id.Replace(line, m => $"<Steam ID {Number(ids, m.Value)}>");
        if (line.Contains('\\') || line.Contains('/'))
        {
            line = Account.Replace(Folder.Replace(line, "$1<user>"), "$1<Steam account>");
            line = InPath(InPath(line, user, "<user>"), pc, "<PC>");
        }
        return line.Count(c => c == '.') < 3 ? line : Address.Replace(line, m => $"<address {Number(addresses, m.Value)}>");
    }

    /// <summary>The first made-up line that doesn't come out right, else null.</summary>
    public static string? SelfCheck()
    {
        const string A = "7656119" + "0000000001", B = "7656119" + "0000000002";  // in two halves: no Steam ID in a public file
        var c = new Cleaner("jane", "JANES-PC");
        return new (string In, string Out)[] {
            ($"1 steam link: ready as Sora (x) {{}} (Steam ID {A}); waiting", "1 steam link: ready as <player 1> (Steam ID <Steam ID 1>); waiting"),
            ($"2 steam link: Join Game: connecting to Ro xas ({B}) again", "2 steam link: Join Game: connecting to <player 2> (<Steam ID 2>) again"),
            ($"3 steam link: the Steam connection to Ro xas ({B}) failed or closed", "3 steam link: the Steam connection to <player 2> (<Steam ID 2>) failed or closed"),
            ($"4 steam link: Ro xas ({B}) joined", "4 steam link: <player 2> (<Steam ID 2>) joined"),
            ($"5 steam link: Ro xas ({B}) tried to connect; refused (a)", "5 steam link: <player 2> (<Steam ID 2>) tried to connect; refused (a)"),
            ("6 steam link: Join Game on Ro xas ignored: this PC", "6 steam link: Join Game on <player> ignored: this PC"),
            ($@"7 save guard: write C:\Users\Jane Doe\Documents\Steam\{A}\a.png -> D:\Jane's games\b", @"7 save guard: write C:\Users\<user>\Documents\Steam\<Steam ID 1>\a.png -> D:\<user>'s games\b"),
            (@"8 mod folder: \\JANES-PC\jane", @"8 mod folder: \\<PC>\<user>"),
            ("9 avatar link: peer 26.1.2.3:7777, listening on 0.0.0.0:7777", "9 avatar link: peer <address 1>:7777, listening on 0.0.0.0:7777"),
            ("10 avatar link: PEER must be ip:port or auto, got \"my.home\"", "10 avatar link: PEER must be ip:port or auto, got \"<what the file says>\""),
            (@"12 D:\janet\final.png", @"12 D:\janet\final.png"),
            ("11 jane: Sora at (1.5, -2.25, 3.0) hits/s 4", "11 jane: Sora at (1.5, -2.25, 3.0) hits/s 4") }
            .Where(t => c.Clean(t.In) != t.Out).Select(t => $"{t.In} -> {c.Clean(t.In)}").FirstOrDefault();
    }
}
