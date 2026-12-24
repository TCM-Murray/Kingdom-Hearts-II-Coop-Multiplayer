// The window a player sees while the game's first start waits for Prepare.cs: what is happening, a bar, or why it can't.
// It runs on its own thread; the work goes on in Program.cs's.
using System.Drawing;
using System.Windows.Forms;

class PrepareWindow : Form
{
    const int LogLines = 530;  // about what a whole run logs: the bar follows the log's lines
    readonly Label title = new() { Text = "Preparing KH2 Coop", AutoSize = true }, text = new() { AutoSize = true }, step = new() { AutoSize = true };
    readonly ProgressBar bar = new() { Maximum = LogLines };
    readonly Button close = new() { Text = "Close", AutoSize = true, Visible = false, Anchor = AnchorStyles.Right, DialogResult = DialogResult.OK };
    readonly ManualResetEventSlim closed = new();
    bool mayClose;
    public bool GivenUp { get; private set; }  // the player closed it while it works
    int lines;

    public static PrepareWindow Open()
    {
        PrepareWindow? made = null;
        using var shown = new ManualResetEventSlim();
        var thread = new Thread(() =>
        {
            Application.SetHighDpiMode(HighDpiMode.SystemAware);
            Application.EnableVisualStyles();
            made = new PrepareWindow();
            made.Shown += (_, _) => shown.Set();
            Application.Run(made);
        }) { IsBackground = true };
        thread.SetApartmentState(ApartmentState.STA);
        thread.Start();
        shown.Wait();
        return made!;
    }

    PrepareWindow()
    {
        Text = "KH2 Coop";
        Font = new Font("Segoe UI", 10);
        title.Font = new Font("Segoe UI Semibold", 15);
        text.Text = "The download has none of the game's files in it, so KH2 Coop makes what it needs from your own copy: "
                  + "Roxas, the co-op labels and two motions.\n\nThis happens only now, and after you update the mod or change texture mods. The game opens by itself when it's done.";
        StartPosition = FormStartPosition.CenterScreen;
        FormBorderStyle = FormBorderStyle.FixedDialog;
        MaximizeBox = false;
        TopMost = true;  // the game's launcher may be in front
        AutoSize = true;
        AutoSizeMode = AutoSizeMode.GrowAndShrink;
        var page = new TableLayoutPanel { AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, ColumnCount = 1, Padding = new Padding(LogicalToDeviceUnits(18)) };
        var width = LogicalToDeviceUnits(500);
        foreach (var c in new Control[] { title, text, bar, step, close })
        {
            c.Margin = new Padding(0, 0, 0, LogicalToDeviceUnits(12));
            c.MaximumSize = new Size(width, 0);
            page.Controls.Add(c);
        }
        bar.MinimumSize = new Size(width, LogicalToDeviceUnits(22));  // without a height here the panel makes it 0 high
        Controls.Add(page);
        close.Click += (_, _) => Close();
        FormClosing += (_, _) => { if (!mayClose) { GivenUp = true; Environment.Exit(2); } };  // the game closes too
        FormClosed += (_, _) => closed.Set();
    }

    void On(Action what) { if (IsHandleCreated && !IsDisposed) BeginInvoke(what); }

    public void Progress(string line) => On(() => bar.Value = Math.Min(++lines, LogLines - 1));
    public void Step(string what) => On(() => step.Text = what + "...");
    public void Done() => On(() => { mayClose = true; Close(); });

    // Shows why it can't, and returns when the player has closed the window.
    public void Message(string what)
    {
        On(() =>
        {
            mayClose = true;
            title.Text = "KH2 Coop can't start yet";
            text.Text = what;
            bar.Visible = step.Visible = false;
            close.Visible = true;
            AcceptButton = CancelButton = close;
            close.Focus();
        });
        closed.Wait();
    }

    public string? PickFolder(string what) => Invoke(() =>
    {
        using var pick = new FolderBrowserDialog { Description = what, UseDescriptionForTitle = true, ShowNewFolderButton = false };
        return pick.ShowDialog(this) == DialogResult.OK ? pick.SelectedPath : null;
    });
}

// prepare.log, with the time of each line; every line also moves the bar, and goes to the console of a quiet run.
class PrepareLog(string path, Action<string> onLine, TextWriter? screen) : StringWriter
{
    readonly StreamWriter file = new(path) { AutoFlush = true };

    public override void WriteLine(string? line)
    {
        try { file.WriteLine($"{DateTime.Now:HH:mm:ss.fff} {line}"); } catch (IOException) { }  // a full disk: the window still says why
        screen?.WriteLine(line);
        onLine(line ?? "");
    }

    public override void WriteLine(object? value) => WriteLine(value?.ToString());
}
