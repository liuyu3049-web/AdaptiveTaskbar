using AdaptiveTaskbar.Core.Models;
using AdaptiveTaskbar.Core.State;
using Xunit;

namespace AdaptiveTaskbar.Core.Tests.State;

public sealed class ColorTransitionControllerTests
{
    [Fact]
    public void SetTarget_BelowMinDistance_DebouncesAndReturnsFalse()
    {
        var ctrl = new ColorTransitionController(durationMs: 160, minChangeDistance: 6.0);
        Assert.True(ctrl.SetTarget(new RgbColor(100, 100, 100), nowMs: 0, immediate: true));

        // Distance = sqrt(2^2 + 2^2 + 2^2) ≈ 3.46 < 6.0
        bool accepted = ctrl.SetTarget(new RgbColor(102, 102, 102), nowMs: 100);
        Assert.False(accepted);
        Assert.False(ctrl.IsAnimating);
        Assert.Equal(new RgbColor(100, 100, 100), ctrl.CurrentColor);
    }

    [Fact]
    public void SetTarget_AboveMinDistance_InterpolatesWithEaseOutToTarget()
    {
        var ctrl = new ColorTransitionController(durationMs: 160, minChangeDistance: 6.0);
        ctrl.SetTarget(new RgbColor(0, 0, 0), nowMs: 0, immediate: true);

        bool accepted = ctrl.SetTarget(new RgbColor(200, 100, 0), nowMs: 1000);
        Assert.True(accepted);
        Assert.True(ctrl.IsAnimating);

        // At midpoint t=0.5, quadratic ease-out = 1 - (1 - 0.5)^2 = 0.75 (> 0.5 linear)
        var mid = ctrl.Tick(1080);
        Assert.Equal(new RgbColor(150, 75, 0), mid);
        Assert.True(ctrl.IsAnimating);

        var end = ctrl.Tick(1160);
        Assert.Equal(new RgbColor(200, 100, 0), end);
        Assert.False(ctrl.IsAnimating);
    }

    [Fact]
    public void SetTarget_Immediate_JumpsWithoutAnimation()
    {
        var ctrl = new ColorTransitionController(durationMs: 160, minChangeDistance: 6.0);
        Assert.True(ctrl.SetTarget(new RgbColor(10, 20, 30), nowMs: 500, immediate: true));
        Assert.False(ctrl.IsAnimating);
        Assert.Equal(new RgbColor(10, 20, 30), ctrl.CurrentColor);
    }

    [Fact]
    public void Reset_ClearsInitializedState_SoNextTargetJumpsImmediately()
    {
        var ctrl = new ColorTransitionController(durationMs: 160, minChangeDistance: 6.0);
        ctrl.SetTarget(new RgbColor(230, 238, 248), nowMs: 0, immediate: true);
        ctrl.Reset();

        Assert.True(ctrl.SetTarget(new RgbColor(20, 20, 20), nowMs: 500, immediate: false));
        Assert.False(ctrl.IsAnimating);
        Assert.Equal(new RgbColor(20, 20, 20), ctrl.CurrentColor);
    }
}
