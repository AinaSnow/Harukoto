// PERF-07b: drive the production queue with a real offscreen WPF Dispatcher.
// Sender identities and the foreground are synthetic. Power messages only
// target a private, invisible HWND on this thread; no broadcasts or real sleep.
using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.InteropServices;
using System.Windows.Interop;
using System.Windows.Threading;

internal static class Perf07FrameTests
{
    static void Check(bool ok, string message) { if (!ok) throw new Exception(message); }

    static void Drain(Dispatcher dispatcher)
    {
        var frame = new DispatcherFrame();
        dispatcher.BeginInvoke(DispatcherPriority.ContextIdle, new Action(() => frame.Continue = false));
        Dispatcher.PushFrame(frame);
    }

    [DllImport("user32.dll", EntryPoint = "SendMessageW")]
    static extern IntPtr SendMessage(IntPtr target, int message, IntPtr wParam, IntPtr lParam);

    static void PowerTransitions(Dispatcher dispatcher)
    {
        var a = new IntPtr(1);
        var front = a;
        var queue = new CandidateFrameQueue(dispatcher, () => front);
        var seen = new List<int>();
        Action<int> show = seq => Check(queue.TryShow(a, () => seen.Add(seq)), "unexpected rejection");
        const int suspend = 4, automatic = 18, interactive = 7;
        var parameters = new HwndSourceParameters("Harukoto-Power-Test") {
            WindowStyle = unchecked((int)0x80000000), Width = 1, Height = 1
        };
        using (var receiver = new HwndSource(parameters)) {
            receiver.AddHook(queue.PowerHook(() => seen.Add(0)));
            Action<int> signal = reason => SendMessage(receiver.Handle, 0x0218, new IntPtr(reason), IntPtr.Zero);

            // Without the hook, the same HWND receives both old frames (11, 12)
            // even though a power transition happened before Dispatcher dispatch.
            show(10); Drain(dispatcher);
            signal(interactive); signal(automatic); Drain(dispatcher);
            Check(seen.SequenceEqual(new[] { 10 }), "late wake cleared a newly started renderer");
            show(11);
            queue.PostBarrier(() => seen.Add(-1));
            show(12);
            signal(suspend); signal(suspend); signal(automatic);
            Check(seen.SequenceEqual(new[] { 10 }), "power hook ran WPF work inline");
            Drain(dispatcher);
            Check(seen.SequenceEqual(new[] { 10, -1, 0 }), "stale same-HWND batch crossed sleep or barrier lost");

            // User-present may arrive after the first post-wake frame was already
            // shown. Neither that nor an unrelated power-status change may hide it.
            seen.Clear();
            show(20); signal(automatic); show(21); Drain(dispatcher);
            signal(interactive); signal(interactive); signal(automatic); signal(10); Drain(dispatcher);
            Check(seen.SequenceEqual(new[] { 21 }), "duplicate wake cleared a fresh frame");

            // Deliver suspend separately, then wake with only the interactive
            // signal. Drop a frame pending between notifications. A same-HWND
            // packet after wake must start a new batch and survive the reset.
            seen.Clear();
            signal(suspend); Drain(dispatcher);
            show(30); signal(interactive); show(31); show(32); signal(automatic);
            Drain(dispatcher);
            Check(seen.SequenceEqual(new[] { 0, 0, 32 }), "reset reordered across first fresh frame");

            // Power can re-enter a running render. Model its final pre-show guard.
            seen.Clear();
            queue.TryShow(a, () => {
                var epoch = queue.PowerEpoch;
                signal(suspend); signal(automatic);
                show(41);
                if (epoch == queue.PowerEpoch) seen.Add(40);
            });
            Drain(dispatcher);
            Check(seen.SequenceEqual(new[] { 0, 41 }), "reentrant power did not retire old layout");

            seen.Clear();
            signal(suspend); signal(automatic); show(50);
            front = new IntPtr(2);
            Drain(dispatcher);
            Check(seen.SequenceEqual(new[] { 0 }), "wake bypassed dispatch foreground check");
        }
        Console.WriteLine("PASS: private HWND synthetic sleep/wake, stale batches, duplicate wakes, reentrancy and focus");
    }

    [STAThread] static int Main()
    {
        try {
            var dispatcher = Dispatcher.CurrentDispatcher;
            var a = new IntPtr(1);
            var b = new IntPtr(2);
            var front = a;
            int checks = 0;
            var queue = new CandidateFrameQueue(dispatcher, () => { ++checks; return front; });
            var seen = new List<int>();

            // Same priority and burst size as the former one-post-per-message path.
            int control = 0;
            for (int i = 1; i <= 132; ++i) dispatcher.BeginInvoke(new Action(() => ++control));
            Drain(dispatcher);
            Check(control == 132, "unbatched control");
            for (int i = 1; i <= 132; ++i) {
                int sequence = i;
                Check(queue.TryShow(a, () => seen.Add(sequence)), "accepted burst update rejected");
            }
            Check(seen.Count == 0 && checks == 132, "synchronous apply or missing foreground check");
            Drain(dispatcher);
            Check(seen.SequenceEqual(new[] { 132 }) && checks == 133, "burst applied a stale update");
            Console.WriteLine("PERF-07: {0} unbatched callbacks, 132 accepted shows, {1} apply, last sequence {2}",
                              control, seen.Count, seen[0]);

            // Both receipt and dispatch check the foreground; neither rejected show is visible.
            seen.Clear();
            Check(!queue.TryShow(b, () => seen.Add(1)), "wrong sender was accepted");
            Check(queue.TryShow(a, () => seen.Add(2)), "valid sender rejected");
            front = b;
            Drain(dispatcher);
            Check(seen.Count == 0, "focus loss was ignored");
            front = a;

            // Hide and close are independent ordered barriers, including hide then show.
            queue.TryShow(a, () => seen.Add(1));
            queue.PostBarrier(() => seen.Add(-1));
            queue.TryShow(a, () => seen.Add(2));
            queue.TryShow(a, () => seen.Add(3));
            queue.PostBarrier(() => seen.Add(-2));
            queue.TryShow(a, () => seen.Add(4));
            Drain(dispatcher);
            Check(seen.SequenceEqual(new[] { 1, -1, 3, -2, 4 }), "show crossed a hide/close barrier");

            // A-B-A: switch the fake foreground at receipt and again at each dispatch.
            seen.Clear();
            queue.TryShow(a, () => { seen.Add(1); front = b; });
            front = b;
            queue.TryShow(b, () => { seen.Add(2); front = a; });
            front = a;
            queue.TryShow(a, () => seen.Add(3));
            Drain(dispatcher);
            Check(seen.SequenceEqual(new[] { 1, 2, 3 }), "different senders were merged");

            // New work posted from a running callback must get its own dispatch.
            seen.Clear();
            queue.TryShow(a, () => {
                seen.Add(1);
                queue.TryShow(a, () => seen.Add(3));
                seen.Add(2);
            });
            Drain(dispatcher);
            Check(seen.SequenceEqual(new[] { 1, 2, 3 }), "reentrant show was swallowed or ran inline");

            // An older callback must not clear a different batch already waiting behind it.
            seen.Clear();
            queue.TryShow(a, () => { seen.Add(1); front = b; queue.TryShow(b, () => seen.Add(3)); });
            front = b;
            queue.TryShow(b, () => seen.Add(2));
            front = a;
            Drain(dispatcher);
            Check(seen.SequenceEqual(new[] { 1, 3 }), "older dispatch cleared newer pending batch");
            Console.WriteLine("PASS: focus checks, ordered barriers, A-B-A, reentrancy and newer pending batch");
            PowerTransitions(dispatcher);
            return 0;
        } catch (Exception error) {
            Console.Error.WriteLine(error);
            return 1;
        }
    }
}
