using AdaptiveTaskbar.Core.Models;

namespace AdaptiveTaskbar.Core.State;

public sealed class ColorTransitionController
{
    private readonly int _durationMs;
    private readonly double _minChangeDistance;
    private bool _initialized;
    private RgbColor _startColor;
    private RgbColor _targetColor;
    private long _startTimeMs;

    public ColorTransitionController(int durationMs = 160, double minChangeDistance = 6.0)
    {
        _durationMs = Math.Max(0, durationMs);
        _minChangeDistance = Math.Max(0.0, minChangeDistance);
    }

    public RgbColor CurrentColor { get; private set; }
    public RgbColor TargetColor => _targetColor;
    public bool IsAnimating { get; private set; }

    public void Reset()
    {
        _initialized = false;
        IsAnimating = false;
    }

    public bool SetTarget(RgbColor newTarget, long nowMs, bool immediate = false)
    {
        if (!_initialized || immediate || _durationMs == 0)
        {
            _initialized = true;
            _startColor = newTarget;
            _targetColor = newTarget;
            CurrentColor = newTarget;
            _startTimeMs = nowMs;
            IsAnimating = false;
            return true;
        }

        if (_targetColor.DistanceTo(newTarget) < _minChangeDistance)
        {
            return false;
        }

        Tick(nowMs);
        _startColor = CurrentColor;
        _targetColor = newTarget;
        _startTimeMs = nowMs;
        IsAnimating = true;
        return true;
    }

    public RgbColor Tick(long nowMs)
    {
        if (!IsAnimating)
        {
            return CurrentColor;
        }

        long elapsed = nowMs - _startTimeMs;
        if (elapsed >= _durationMs)
        {
            CurrentColor = _targetColor;
            IsAnimating = false;
            return CurrentColor;
        }

        if (elapsed <= 0)
        {
            CurrentColor = _startColor;
            return CurrentColor;
        }

        double t = (double)elapsed / _durationMs;
        double eased = 1.0 - (1.0 - t) * (1.0 - t);
        CurrentColor = RgbColor.Lerp(_startColor, _targetColor, eased);
        return CurrentColor;
    }
}
