using System.Diagnostics;
using System.IO.Pipes;
using System.Security.AccessControl;
using System.Security.Principal;
using System.Threading.Channels;
using AdaptiveTaskbar.Core.Ipc;

namespace AdaptiveTaskbar.App.Services;

internal sealed class TapPipeServer : IDisposable
{
    private sealed class ConnectedClient : IDisposable
    {
        public NamedPipeServerStream Stream { get; }
        public Channel<TapCommandFrame> Outbound { get; }
        public CancellationTokenSource Cts { get; } = new();

        public ConnectedClient(NamedPipeServerStream stream)
        {
            Stream = stream;
            Outbound = Channel.CreateBounded<TapCommandFrame>(new BoundedChannelOptions(32)
            {
                SingleReader = true,
                SingleWriter = false,
                FullMode = BoundedChannelFullMode.DropOldest
            });
        }

        public void Dispose()
        {
            Outbound.Writer.TryComplete();
            Cts.Cancel();
            try { Stream.Dispose(); } catch { /* ignore */ }
            Cts.Dispose();
        }
    }

    private readonly string _pipeName;
    private readonly CancellationTokenSource _cts = new();
    private readonly object _clientsLock = new();
    private readonly List<ConnectedClient> _clients = [];
    private Task? _acceptTask;

    public event Action? ClientConnected;

    public TapPipeServer()
    {
        int sessionId = Process.GetCurrentProcess().SessionId;
        _pipeName = $"AdaptiveTaskbar_{sessionId}";
    }

    public string PipeName => _pipeName;

    public bool HasConnectedClient
    {
        get
        {
            lock (_clientsLock)
            {
                return _clients.Count > 0;
            }
        }
    }

    public void Start()
    {
        if (_acceptTask is not null)
        {
            return;
        }
        _acceptTask = Task.Run(() => AcceptLoopAsync(_cts.Token));
    }

    public void Send(TapCommandFrame frame)
    {
        lock (_clientsLock)
        {
            for (int i = _clients.Count - 1; i >= 0; i--)
            {
                var client = _clients[i];
                if (!client.Stream.IsConnected)
                {
                    client.Dispose();
                    _clients.RemoveAt(i);
                    continue;
                }
                client.Outbound.Writer.TryWrite(frame);
            }
        }
    }

    public void SendAndDrainBrief(TapCommandFrame frame, int timeoutMs = 250)
    {
        byte[] buf = new byte[TapProtocol.FrameSize];
        TapProtocol.Encode(frame, buf);

        List<ConnectedClient> snapshot;
        lock (_clientsLock)
        {
            snapshot = [.. _clients];
        }

        var writes = new List<Task>(snapshot.Count);
        foreach (var client in snapshot)
        {
            if (client.Stream.IsConnected)
            {
                writes.Add(Task.Run(async () =>
                {
                    try
                    {
                        using var cts = new CancellationTokenSource(timeoutMs);
                        await client.Stream.WriteAsync(buf, cts.Token).ConfigureAwait(false);
                    }
                    catch
                    {
                        // best-effort shutdown restore
                    }
                }));
            }
        }

        if (writes.Count > 0)
        {
            try { Task.WaitAll(writes.ToArray(), timeoutMs); } catch { /* ignore */ }
        }
    }

    private async Task AcceptLoopAsync(CancellationToken ct)
    {
        while (!ct.IsCancellationRequested)
        {
            NamedPipeServerStream? server = null;
            try
            {
                server = CreateSecuredPipeServer();
                await server.WaitForConnectionAsync(ct).ConfigureAwait(false);

                var connected = new ConnectedClient(server);
                server = null;

                lock (_clientsLock)
                {
                    _clients.Add(connected);
                }

                _ = Task.Run(() => WriterLoopAsync(connected, ct), CancellationToken.None);
                ClientConnected?.Invoke();
            }
            catch (OperationCanceledException)
            {
                server?.Dispose();
                break;
            }
            catch (Exception)
            {
                server?.Dispose();
                try { await Task.Delay(250, ct).ConfigureAwait(false); } catch { break; }
            }
        }
    }

    private async Task WriterLoopAsync(ConnectedClient client, CancellationToken serverCt)
    {
        byte[] buffer = new byte[TapProtocol.FrameSize];
        using var linked = CancellationTokenSource.CreateLinkedTokenSource(serverCt, client.Cts.Token);
        var ct = linked.Token;

        try
        {
            await foreach (var frame in client.Outbound.Reader.ReadAllAsync(ct).ConfigureAwait(false))
            {
                if (!client.Stream.IsConnected)
                {
                    break;
                }
                TapProtocol.Encode(frame, buffer);
                await client.Stream.WriteAsync(buffer.AsMemory(0, TapProtocol.FrameSize), ct).ConfigureAwait(false);
            }
        }
        catch (Exception)
        {
            // Pipe broken or cancelled; clean up below
        }
        finally
        {
            lock (_clientsLock)
            {
                _clients.Remove(client);
            }
            client.Dispose();
        }
    }

    private NamedPipeServerStream CreateSecuredPipeServer()
    {
        var security = new PipeSecurity();
        var currentUser = WindowsIdentity.GetCurrent().User;
        if (currentUser is not null)
        {
            security.AddAccessRule(new PipeAccessRule(
                currentUser,
                PipeAccessRights.ReadWrite | PipeAccessRights.CreateNewInstance,
                AccessControlType.Allow));
        }

        return NamedPipeServerStreamAcl.Create(
            _pipeName,
            PipeDirection.Out,
            NamedPipeServerStream.MaxAllowedServerInstances,
            PipeTransmissionMode.Byte,
            PipeOptions.Asynchronous,
            inBufferSize: 0,
            outBufferSize: 4096,
            security);
    }

    public void Dispose()
    {
        _cts.Cancel();
        lock (_clientsLock)
        {
            foreach (var c in _clients)
            {
                c.Dispose();
            }
            _clients.Clear();
        }
        _cts.Dispose();
    }
}
