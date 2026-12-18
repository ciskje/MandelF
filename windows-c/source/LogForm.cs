namespace MandelbrotViewer;

// Read-only dialog for the log/diagnostics, with a copy-to-clipboard button.
internal sealed class LogForm : Form
{
    public LogForm(string text)
    {
        Text = Lang.Get("l.title");
        Program.ApplyIcon(this);
        StartPosition = FormStartPosition.CenterParent;
        FormBorderStyle = FormBorderStyle.Sizable;
        MaximizeBox = true;
        MinimizeBox = true;
        ClientSize = new Size(720, 480);
        MinimumSize = new Size(440, 320);

        var txt = new TextBox
        {
            Multiline = true,
            ReadOnly = true,
            ScrollBars = ScrollBars.Both,
            WordWrap = false,
            HideSelection = true,
            Font = new Font("Consolas", 9.75f),
            Dock = DockStyle.Fill,
            Text = text,
        };

        var closeBtn = new Button { Text = Lang.Get("b.close"), Dock = DockStyle.Right, Width = 90, DialogResult = DialogResult.OK };
        var copyBtn = new Button { Text = Lang.Get("l.copy"), Dock = DockStyle.Right, Width = 165 };
        copyBtn.Click += (s, e) =>
        {
            Clipboard.SetText(txt.Text);
            copyBtn.Text = Lang.Get("l.copied");
        };

        var tips = new ToolTip();
        tips.SetToolTip(copyBtn, Lang.Get("tt.lcopy"));
        tips.SetToolTip(closeBtn, Lang.Get("tt.bclose"));
        tips.SetToolTip(txt, Lang.Get("tt.ltext"));
        FormClosed += (s, e) => tips.Dispose();

        var bottom = new Panel { Dock = DockStyle.Bottom, Height = 40, Padding = new Padding(6) };
        bottom.Controls.Add(copyBtn);
        bottom.Controls.Add(closeBtn);

        Controls.Add(txt);
        Controls.Add(bottom);

        Shown += (s, e) =>
        {
            txt.SelectionStart = 0;
            txt.SelectionLength = 0;
            closeBtn.Focus();
        };

        AcceptButton = closeBtn;
        CancelButton = closeBtn;
    }
}
