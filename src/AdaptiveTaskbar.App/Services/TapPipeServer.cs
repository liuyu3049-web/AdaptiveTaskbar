using System.Diagnostics;
using System.IO.Pipes;
using AdaptiveTaskbar.Core.Ipc;

namespace AdaptiveTaskbar.App.Services;

internal sealed class TapPipeServer : IDisposable
{
    private readonly string _pipeName;
    private readonly CancellationTokenSource _cts = new();
    private readonly object _clientsLock = new();
    private readonly List<NamedPipeServerStream> _clients = [];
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
        byte[] buffer = new byte[TapProtocol.FrameSize];
        TapProtocol.Encode(frame, buffer);

        lock (_clientsLock)
        {
            for (int i = _clients.Count - 1; i >= 0; i--)
            {
                var client = _clients[i];
                try
                {
                    if (!client.IsConnected)
                    {
                        client.Dispose();
                        _clients.RemoveAt(i);
                        continue;
                    }
                    client.Write(buffer, 0, buffer.Length);
                    client.Flush();
                }
                catch (Exception)
                {
                    try { client.Dispose(); } catch { /* ignore */ }
                    _clients.RemoveAt(i);
                }
            }
        }
    }

    private async Task AcceptLoopAsync(CancellationToken ct)
    {
        while (!ct.IsCancellationRequested)
        {
            NamedPipeServerStream? server = null;
            try
            {
                server = new NamedPipeServerStream(
                    _pipeName,
                    PipeDirection.Out,
                    NamedPipeServerStream.MaxAllowedServerInstances,
                    PipeTransmissionMode.Byte,
                    PipeOptions.Asynchronous);

                await server.WaitForConnectionAsync(ct).ConfigureAwait(false);

                lock (_clientsLock)
                {
                    _clients.Add(server);
                }
                server = null;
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

    public void Dispose()
    {
        _cts.Cancel();
        lock (_clientsLock)
        {
            foreach (var c in _clients)
            {
                try { c.Dispose(); } catch { /* ignore */ }
            }
            _clients.Clear();
        }
        _cts.Dispose();
    }
}
