// PERF-07: count actual Width transitions, not guessed render times or displayed frames.
// Never show a window or read the user's layout. All updates reuse one production XAML tree.
using System;
using System.ComponentModel;
using System.Windows;
using System.Windows.Automation;
using System.Windows.Controls;
using System.Windows.Markup;
using System.Windows.Media;

internal static class Perf07LayoutTests
{
    static void Check(bool ok, string message) { if (!ok) throw new Exception(message); }

    static Size Update(Window window, WrapPanel panel, LayoutOptions options, Rect work, bool wide, int selected)
    {
        string text = "0\n0\nab\t" + selected + "\t1 / 1";
        int count = wide ? 7 : 2;
        for (int i = 0; i < count; ++i) text += "\n" + (wide ? "Wide candidate " : "A") + i;
        CandidatePayload packet;
        Check(CandidatePayload.TryParse(CandidatePayload.TagV1, text, out packet), "invalid fixture");
        ((TextBlock)window.FindName("Preedit")).Text = packet.Preedit;
        ((TextBlock)window.FindName("PageIndicator")).Text = packet.PageIndicator;
        var root = (FrameworkElement)window.Content;
        root.LayoutTransform = Transform.Identity;
        double limit = Math.Max(480, Math.Min(options.Width, work.Width));
        CandidateLayout.Apply(root, panel, options, limit);
        CandidateView.Render(panel, packet.RenderFields, packet.Highlighted, -1, packet.Expanded, options);
        CandidateLayout.FitToWorkArea(window, work.Size);
        var size = new Size(window.Width, root.DesiredSize.Height);
        root.Arrange(new Rect(size));
        root.UpdateLayout();
        var location = CandidateLayout.Place(work, work.BottomRight, size);
        Check(location.X >= work.Left - .05 && location.Y >= work.Top - .05 &&
              location.X + size.Width <= work.Right + .05 && location.Y + size.Height <= work.Bottom + .05,
              "fitted window outside work area");
        Check(panel.Children.Count == count && panel.Width <= panel.MaxWidth, "row count or width");
        var palette = CandidateTheme.Resolve(options.Theme, options.ColorMode);
        for (int i = 0; i < count; ++i) {
            var button = (Button)panel.Children[i];
            Check((int)button.Tag == i && AutomationProperties.GetName(button) == (i + 1) + " " + packet.Candidates[i].Text,
                  "stale candidate or changed index");
            var expected = (SolidColorBrush)(i == selected ? palette.Highlight : palette.Idle);
            Check(((SolidColorBrush)button.Background).Color == expected.Color, "stale highlight");
            Check(button.ActualWidth > 0 && button.ActualHeight > 0, "empty candidate at index " + i + " in " + size);
        }
        return size;
    }

    // Vary the renderer transform between row preparation and final placement.
    // Assert in device pixels independently of DeviceWorkArea and Place.
    static void CheckDpiTransitions(Window window, WrapPanel panel)
    {
        var root = (FrameworkElement)window.Content;
        var options = new LayoutOptions { Width = 1000, Theme = LayoutOptions.ThemeCapsule, ColorMode = 1 };
        int count = 0, wrong = 0, stableWrong = 0;
        var scales = new[] { 1.0, 1.25, 1.5, 1.75, 2.0 };
        foreach (var pixels in new[] { new Rect(-1919, -299, 1852, 1031), new Rect(1920, 41, 1337, 697),
                                      new Rect(-128, -1080, 120, 160) })
        foreach (double before in scales) {
            var start = new Matrix(1 / before, 0, 0, 1 / before, 0, 0);
            var area = new CandidateLayout.FrameArea(pixels, start);
            var initial = Update(window, panel, options, area.Initial, true, 6);
            foreach (double after in scales) {
                var final = new Matrix(1 / after, 0, 0, 1 / after, 0, 0);
                foreach (var anchor in new[] { pixels.TopLeft, pixels.TopRight, pixels.BottomLeft, pixels.BottomRight,
                        new Point(pixels.Left + 107, pixels.Top + 90), new Point(pixels.Left - 70, pixels.Bottom + 70) }) {
                    var where = CandidateLayout.FitAndPlace(window, area, final, (int)anchor.X, (int)anchor.Y);
                    double width = window.Width * after, height = root.DesiredSize.Height * after;
                    double left = Math.Max(pixels.Left, Math.Min(pixels.Right - width, anchor.X - root.Margin.Left * after));
                    double top = Math.Max(pixels.Top, Math.Min(pixels.Bottom - height, anchor.Y - root.Margin.Top * after));
                    bool ok = width <= pixels.Width + .1 && height <= pixels.Height + .1 &&
                              Math.Abs(where.X * after - left) < .1 && Math.Abs(where.Y * after - top) < .1;
                    if (!ok) {
                        if (wrong == 0) Console.Error.WriteLine("DPI {0}->{1}, work {2}, expected px {3},{4}, got {5},{6}",
                            before, after, pixels, left, top, where.X * after, where.Y * after);
                        ++wrong;
                        if (before == after) ++stableWrong;
                    }
                    ++count;
                }
            }
            CandidateLayout.FitAndPlace(window, area, start, (int)pixels.Left, (int)pixels.Top);
            Check(Math.Abs(window.Width - initial.Width) < .05 && Math.Abs(root.DesiredSize.Height - initial.Height) < .05,
                  "DPI round trip changed original fit");
        }
        var fallback = new Rect(10, 24, 800, 600);
        var logical = new CandidateLayout.FrameArea(fallback);
        Check(logical.At(new Matrix(.5, 0, 0, .5, 0, 0)) == fallback, "logical fallback scaled twice");
        Console.WriteLine("PERF-07d: {0} simulated placements, {1} wrong ({2} unchanged-scale)", count, wrong, stableWrong);
        Check(count == 450 && wrong == 0, "inconsistent placement across DPI samples");
    }

    [STAThread] static int Main()
    {
        try {
            Window window;
            using (var stream = typeof(Perf07LayoutTests).Assembly.GetManifestResourceStream("CandidateWindow.xaml"))
                window = (Window)XamlReader.Load(stream);
            var panel = CandidateLayout.Create(window);
            int changes = 0, repeats = 0, redundant = 0, transitions = 0;
            var width = DependencyPropertyDescriptor.FromProperty(FrameworkElement.WidthProperty, typeof(WrapPanel));
            EventHandler changed = delegate { ++changes; };
            width.AddValueChanged(panel, changed);
            foreach (double dpi in new[] { 96, 120, 144, 192 })
            foreach (int maximum in new[] { 480, 1000 }) {
                var work = CandidateLayout.DeviceWorkArea(new Rect(-960, -160, 960, 540),
                    new Matrix(96 / dpi, 0, 0, 96 / dpi, 0, 0));
                var options = new LayoutOptions { Width = maximum, Theme = LayoutOptions.ThemeCapsule, ColorMode = 1 };
                var compact = Update(window, panel, options, work, false, 0);
                double row = panel.Width;
                Check(row < panel.MaxWidth, "short fixture unexpectedly fills row");
                int before = changes;
                for (int i = 1; i <= 12; ++i) {
                    var current = Update(window, panel, options, work, false, i % 2);
                    Check(current == compact && panel.Width == row, "highlight changed geometry");
                    ++repeats;
                }
                redundant += changes - before;
                before = changes;
                Update(window, panel, options, work, true, 6);
                Check(panel.Width > row, "long row failed to expand");
                var restored = Update(window, panel, options, work, false, 1);
                Check(restored == compact && panel.Width == row, "short row failed to recover");
                transitions += changes - before;
            }
            width.RemoveValueChanged(panel, changed);
            Console.WriteLine("PERF-07: {0} repeated updates, {1} redundant Width changes, {2} expansion/shrink changes",
                              repeats, redundant, transitions);
            Check(redundant == 0 && transitions == 16, "unexpected intermediate panel widths");
            CheckDpiTransitions(window, panel);
            return 0;
        } catch (Exception error) {
            Console.Error.WriteLine(error);
            return 1;
        }
    }
}
