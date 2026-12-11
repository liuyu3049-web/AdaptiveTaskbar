using System.Text.Json;
using System.Text.Json.Serialization;

namespace AdaptiveTaskbar.Core.Models;

public sealed class AppConfig
{
    public bool Enabled { get; set; } = true;
    public TaskbarAppearanceMode DesktopStyle { get; set; } = TaskbarAppearanceMode.Clear;
    public DesktopTextMode DesktopTextMode { get; set; } = DesktopTextMode.Auto;
    public BottomTaskbarSamplingMode BottomTaskbarSamplingMode { get; set; } = BottomTaskbarSamplingMode.BottomEdge;
    public int TransitionDurationMs { get; set; } = 160;
    public int PollIntervalMs { get; set; } = 300;
    public double LuminanceHighThreshold { get; set; } = 0.42;
    public double LuminanceLowThreshold { get; set; } = 0.36;
    public double LuminanceInitialThreshold { get; set; } = 0.39;
    public double ColorChangeMinDistance { get; set; } = 6.0;
    public List<string> ExcludedProcesses { get; set; } = [];
}

public static class AppConfigStore
{
    private static readonly JsonSerializerOptions SerializerOptions = new()
    {
        WriteIndented = true,
        PropertyNameCaseInsensitive = true,
        Converters = { new JsonStringEnumConverter() }
    };

    public static AppConfig Load(string path)
    {
        if (!File.Exists(path))
        {
            return new AppConfig();
        }

        try
        {
            string json = File.ReadAllText(path);
            var config = JsonSerializer.Deserialize<AppConfig>(json, SerializerOptions);
            if (config is null)
            {
                return new AppConfig();
            }

            config.ExcludedProcesses ??= [];
            return config;
        }
        catch (Exception)
        {
            return new AppConfig();
        }
    }

    public static void Save(string path, AppConfig config)
    {
        string? directory = Path.GetDirectoryName(path);
        if (!string.IsNullOrEmpty(directory))
        {
            Directory.CreateDirectory(directory);
        }

        string json = JsonSerializer.Serialize(config, SerializerOptions);
        File.WriteAllText(path, json);
    }
}
