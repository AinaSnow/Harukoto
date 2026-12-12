// PERF-07b: drive the production queue with a real offscreen WPF Dispatcher.
// Sender identities and the foreground are synthetic; no IPC or visible HWND.
using System;
using System.Collections.Generic;
using System.Linq;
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
            return 0;
        } catch (Exception error) {
            Console.Error.WriteLine(error);
            return 1;
        }
    }
}
