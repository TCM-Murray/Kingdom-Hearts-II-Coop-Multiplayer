using System.Diagnostics;
using System.Drawing;
using System.Windows.Forms;

namespace SceneEditor;

// The downloaded version's first start: finds OpenKH, says what is missing and how to get it. Shown again only if a needed
// thing is gone.
class Setup : Form
{
    static readonly string Kept = Path.Combine(Program.Home, "settings.txt");  // OpenKH's folder

    public static bool Ready(bool ask)
    {
        bool first = !File.Exists(Kept);
        var kept = first ? "" : File.ReadAllText(Kept).Trim();
        Program.Folders = new(IsOpenKh(kept) ? kept : Find());
        first |= Program.Folders.OpenKh != kept;  // moved since: shown once more
        if (first || Missing(Program.Folders))
        {
            if (!ask) return false;
            Application.EnableVisualStyles();
            using var window = new Setup();
            if (window.ShowDialog() != DialogResult.OK) return false;
            File.WriteAllText(Kept, Program.Folders.OpenKh);
        }
        if (ask || !File.Exists(Program.Moves)) TakeMoves(Program.Moves, Program.Folders.ModMoves(), Path.Combine(Program.Home, "cutscene_moves_start.txt"), () => MessageBox.Show(
            "The mod has another cutscene_moves.txt than this editor: the mod was updated, or someone gave you theirs.\n\n" +
            "Yes: go on with the mod's.\nNo: go on with the editor's, and put it into the mod.\n\nThe other one is kept beside the editor.",
            "Cutscene editor", MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes);
        return true;
    }

    static bool Game(Folders f) => File.Exists(Path.Combine(f.Data, "00objentry.bin")) && Directory.Exists(Path.Combine(f.Data, "ard", "us"))
        && Directory.Exists(Path.Combine(f.Data, "anm")) && File.Exists(Path.Combine(f.Data, "obj", "P_EX100.mdlx"));
    static bool IsOpenKh(string folder) => folder != "" && File.Exists(Path.Combine(folder, "OpenKh.Tools.ModsManager.exe"));
    static bool Parts(Folders f) => new[] { "OpenKh.Game.dll", "OpenKh.Kh2AnimEmu.dll", "MonoGame.Framework.dll" }.All(p => File.Exists(Path.Combine(f.OpenKh, "Apps", p)));
    static bool Missing(Folders f) => !IsOpenKh(f.OpenKh) || !Parts(f) || !Game(f);

    // The game's own folder names OpenKH's, once a mod was built (panacea_settings.txt); else the usual places.
    static string Find()
    {
        var likely = new List<string>();
        foreach (var drive in DriveInfo.GetDrives().Where(d => d.DriveType == DriveType.Fixed && d.IsReady).Select(d => d.Name))
        {
            foreach (var steam in new[] { "SteamLibrary", "Steam", @"Program Files (x86)\Steam", @"Games\Steam", @"Program Files\Epic Games", "Epic Games" })
            {
                var games = Path.Combine(drive, steam, steam.Contains("Epic") ? "" : @"steamapps\common");
                if (!Directory.Exists(games)) continue;
                try
                {
                    foreach (var game in Directory.GetDirectories(games, "K*H*"))
                    {
                        var panacea = Path.Combine(game, "panacea_settings.txt");
                        if (File.Exists(panacea) && File.ReadLines(panacea).FirstOrDefault(l => l.StartsWith("mod_path=")) is { } line) likely.Add(Path.GetDirectoryName(line[9..].Trim()));
                        likely.Add(game);
                    }
                }
                catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
            }
            likely.Add(Path.Combine(drive, "openkh"));
        }
        for (var up = new DirectoryInfo(Program.Home); up != null; up = up.Parent) likely.AddRange(new[] { up.FullName, Path.Combine(up.FullName, "openkh") });
        return likely.Where(f => !string.IsNullOrEmpty(f) && IsOpenKh(f)).OrderBy(f => !Game(new(f))).FirstOrDefault() ?? "";
    }

    // The editor's own file and the mod's must be one: the mod's to begin with; where they differ later, the user says which.
    public static void TakeMoves(string own, string[] mods, string start, Func<bool> takeMods)
    {
        static string Text(string file) => File.Exists(file) ? File.ReadAllText(file).Replace("\r", "").Trim() : null;
        var theirs = mods.FirstOrDefault(File.Exists);
        if (Text(own) == null) { if ((theirs ?? start) is var from && File.Exists(from)) File.Copy(from, own); else File.WriteAllText(own, ""); }
        else if (theirs != null && Text(theirs) != Text(own))
        {
            bool take = takeMods();
            File.Copy(take ? own : theirs, Path.Combine(Path.GetDirectoryName(own), $"cutscene_moves_{(take ? "mine" : "mod")}_{DateTime.Now:yyyyMMdd_HHmmss}.txt"));
            if (take) File.Copy(theirs, own, true);
        }
        foreach (var file in mods) if (Text(file) != Text(own)) File.Copy(own, file, true);
    }

    readonly TableLayoutPanel rows = new() { Dock = DockStyle.Fill, ColumnCount = 2, Padding = new(14), AutoScroll = true };
    readonly Button start = new() { Text = "Start", AutoSize = true, DialogResult = DialogResult.OK };

    Setup()
    {
        (Text, ClientSize, StartPosition, Font) = ("Cutscene editor: setup", new(640, 520), FormStartPosition.CenterScreen, SystemFonts.MessageBoxFont);
        rows.ColumnStyles.Add(new(SizeType.Absolute, 34));
        rows.ColumnStyles.Add(new(SizeType.Percent, 100));
        var bottom = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true, FlowDirection = FlowDirection.RightToLeft, Padding = new(8) };
        Button Do(string text, Action click) { var b = new Button { Text = text, AutoSize = true }; b.Click += (_, _) => click(); return b; }
        bottom.Controls.AddRange(new Control[] { start, Do("Check again", () => Look(Program.Folders.OpenKh)), Do("Choose OpenKH's folder...", Choose) });
        Controls.Add(rows);
        Controls.Add(bottom);
        AcceptButton = start;
        Look(Program.Folders.OpenKh);
    }

    void Choose()
    {
        using var pick = new FolderBrowserDialog { Description = "The folder with OpenKh.Tools.ModsManager.exe", UseDescriptionForTitle = true, SelectedPath = Program.Folders.OpenKh };
        if (pick.ShowDialog(this) == DialogResult.OK) Look(pick.SelectedPath);
    }

    void Look(string folder)
    {
        var f = Program.Folders = new(folder);
        bool openkh = IsOpenKh(folder), parts = openkh && Parts(f), game = openkh && Game(f), mod = openkh && f.ModMoves().Length > 0, roxas = mod && File.Exists(Path.Combine(f.Mod, "obj", "P_EX100_RX.mdlx"));
        rows.SuspendLayout();
        while (rows.Controls.Count > 0) rows.Controls[0].Dispose();
        void Row(bool? good, string title, string says, string link = null)  // null: works without it
        {
            var (mark, colour) = good switch { true => ("✓", Color.Green), false => ("✗", Color.Firebrick), _ => ("!", Color.DarkOrange) };
            rows.Controls.Add(new Label { Text = mark, ForeColor = colour, Font = new(Font.FontFamily, 14, FontStyle.Bold), AutoSize = true });
            var text = new FlowLayoutPanel { FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoSize = true, Margin = new(0, 0, 0, 12) };
            text.Controls.Add(new Label { Text = title, Font = new(Font, FontStyle.Bold), AutoSize = true });
            text.Controls.Add(new Label { Text = says, AutoSize = true, MaximumSize = new(550, 0) });
            if (link != null)
            {
                var go = new LinkLabel { Text = link, AutoSize = true };
                go.LinkClicked += (_, _) => Process.Start(new ProcessStartInfo(link) { UseShellExecute = true });
                text.Controls.Add(go);
            }
            rows.Controls.Add(text);
        }
        Row(parts, "OpenKH", parts ? folder : openkh ? $"{folder}\nis an older OpenKH without the parts this editor draws with (its Apps folder). In the Mods Manager: Settings > Check for update." : folder == "" ? "Not found on its own. If you have it, choose its folder below: the one with OpenKh.Tools.ModsManager.exe. If not, get it here:"
            : $"{folder} isn't OpenKH's folder: OpenKh.Tools.ModsManager.exe isn't in it.", openkh ? null : "https://openkh.dev/");
        if (parts && f.Release != Program.MadeWith) Row(null, "Another OpenKH release", $"This editor was made with {Program.MadeWith}, yours is {(f.Release == "" ? "not named" : f.Release)}. It should work; if it stops with an error, this may be why.");
        Row(game, "Kingdom Hearts II's files", game ? f.Data : "Not extracted yet. Open OpenKH's Mods Manager, choose Settings > Run wizard, and on the page about the game's data tick KH2 "
            + "and extract it. OpenKH says it takes 43 GB. The editor draws the cutscenes from your own copy of the game; none of it comes with this download.");
        Row(mod ? true : null, "KH2 Coop mod", mod ? "Found: what you save goes into the mod." : "Not found. You can look and try things out, but only this mod shows your changes in the game. "
            + "Install it in the Mods Manager; the editor finds it at its next start.");
        if (mod) Row(roxas ? true : null, "Roxas's look", roxas ? "Found." : "Not built yet: Roxas looks like Sora here until you press Build in the Mods Manager.");
        Row(null, "Good to know", "The game shows your changes while the other player is connected, from the next cutscene on, and both of you need the same cutscene_moves.txt. "
            + "The preview pictures are made on this PC the first time you open them: some minutes, about 600 MB. README.txt says how to use the editor.");
        start.Enabled = parts && game;
        rows.ResumeLayout();
    }
}
