// Test-only WPF receiver. Never registers a production candidate window.
using System;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Interop;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;

internal static class Perf02Renderer
{
    [StructLayout(LayoutKind.Sequential)]
    struct Packet { public IntPtr Tag; public int Bytes; public IntPtr Text; }

    [STAThread]
    static void Main()
    {
        var app = new Application { ShutdownMode = ShutdownMode.OnExplicitShutdown };
        Window window;
        using (var stream = typeof(Perf02Renderer).Assembly.GetManifestResourceStream("CandidateWindow.xaml"))
            window = (Window)XamlReader.Load(stream);
        window.Opacity = 0;
        window.ShowActivated = window.ShowInTaskbar = window.IsHitTestVisible = false;
        window.WindowStartupLocation = WindowStartupLocation.Manual;
        var strip = CandidateLayout.Create(window);
        var preedit = (TextBlock)window.FindName("Preedit");
        var header = (FrameworkElement)window.FindName("CompositionHeader");
        var page = (TextBlock)window.FindName("PageIndicator");
        var chip = (Border)window.FindName("PageChip");
        var rows = new System.Collections.Generic.List<string>();
        using (var drawn = new EventWaitHandle(false, EventResetMode.AutoReset,
                    @"Local\HarukotoPerf02-" + Process.GetCurrentProcess().Id))
        using (var receiver = new HwndSource(new HwndSourceParameters("Perf02-" + Guid.NewGuid())
                    { WindowStyle = unchecked((int)0x80000000), Width = 1, Height = 1 }))
        {
            long latest = 0;
            receiver.AddHook(delegate(IntPtr hwnd, int msg, IntPtr sender, IntPtr data, ref bool handled)
            {
                if (msg == 0x10)
                {
                    handled = true;
                    app.Dispatcher.BeginInvoke(DispatcherPriority.ContextIdle, new Action(app.Shutdown));
                    return IntPtr.Zero;
                }
                if (msg != 0x4a) return IntPtr.Zero;
                var received = Stopwatch.GetTimestamp();
                var packet = (Packet)Marshal.PtrToStructure(data, typeof(Packet));
                long tag = packet.Tag.ToInt64(), seq = sender.ToInt64();
                if (!CandidatePayload.ValidPacket(tag, packet.Bytes)) return IntPtr.Zero;
                CandidatePayload parsed;
                if (!CandidatePayload.TryParse(tag, Marshal.PtrToStringUni(packet.Text, packet.Bytes / 2 - 1), out parsed)
                    || parsed.Hide) return IntPtr.Zero;
                handled = true;
                var queued = Stopwatch.GetTimestamp();
                app.Dispatcher.BeginInvoke(new Action(() =>
                {
                    var begin = Stopwatch.GetTimestamp();
                    latest = seq;
                    preedit.Text = parsed.Preedit;
                    header.Visibility = Visibility.Visible;
                    page.Text = parsed.PageIndicator;
                    chip.Visibility = page.Text.Length > 0 ? Visibility.Visible : Visibility.Collapsed;
                    var work = CandidateLayout.Prepare(window, strip, parsed.X, parsed.Y);
                    var options = CandidateLayout.Current.Copy();
                    options.Font = (int)CandidateLayout.FontSize;
                    CandidateView.Render(strip, parsed.RenderFields, parsed.Highlighted, -1, parsed.Expanded, options);
                    CandidateLayout.Show(window, work, parsed.X, parsed.Y);
                    var applied = Stopwatch.GetTimestamp();
                    // Sample only the most recent visual at render priority.
                    // This counts superseded samples, not dropped monitor frames.
                    app.Dispatcher.BeginInvoke(DispatcherPriority.Render, new Action(() =>
                    {
                        long layout = 0, end = 0;
                        if (seq == latest)
                        {
                            window.UpdateLayout();
                            var visual = (FrameworkElement)window.Content;
                            var bitmap = new RenderTargetBitmap((int)Math.Ceiling(visual.ActualWidth),
                                (int)Math.Ceiling(visual.ActualHeight), 96, 96, PixelFormats.Pbgra32);
                            layout = Stopwatch.GetTimestamp();
                            bitmap.Render(visual);
                            end = Stopwatch.GetTimestamp();
                            drawn.Set();
                        }
                        rows.Add(String.Join(",", seq, received, queued, begin, applied, layout, end));
                    }));
                }));
                return new IntPtr(1);
            });
            Console.WriteLine(receiver.Handle.ToInt64() + "," + Stopwatch.Frequency);
            Console.Out.Flush();
            app.Run();
        }
        foreach (var row in rows) Console.WriteLine(row);
    }
}
