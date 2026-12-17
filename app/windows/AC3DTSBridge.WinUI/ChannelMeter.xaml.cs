using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
namespace Ac3DtsBridge;
public sealed partial class ChannelMeter : UserControl
{
    private double level = -60;
    private bool ready, updating;
    public ChannelMeter()
    {
        InitializeComponent();
        GainSlider.AddHandler(UIElement.DoubleTappedEvent, new DoubleTappedEventHandler(ResetGain), true);
        ready = true;
    }
    private void ResetGain(object sender, DoubleTappedRoutedEventArgs e) { GainSlider.Value = 0; e.Handled = true; }
    public event Action<ChannelMeter>? GainChanged;
    public event Action<ChannelMeter>? SoloChanged;
    public event Action<ChannelMeter>? ClipClearRequested;
    public string Label { get => LabelText.Text; set { LabelText.Text = value; Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(GainSlider, value + " 声道增益"); } }
    public double GainDb
    {
        get => GainSlider.Value;
        set { updating = true; GainSlider.Value = Math.Clamp(value, -12, 12); UpdateGainText(); updating = false; }
    }
    public bool IsSolo
    {
        get => SoloButton.IsChecked == true;
        set { updating = true; SoloButton.IsChecked = value; UpdateSoloColor(); updating = false; }
    }
    public void SetLevel(double value)
    {
        level = double.IsFinite(value) ? Math.Clamp(value, -60, 12) : -60;
        ValueText.Text = level <= -59.9 ? "−∞" : level.ToString("0");
        Fill.Height = Math.Max(0, Track.ActualHeight * (Math.Clamp(level, -60, 0) + 60) / 60);
    }
    public void SetOverload(bool held, bool outputView) { bool visible = held && outputView; ClipReset.Opacity = visible ? 1 : 0; ClipReset.IsHitTestVisible = visible; ClipReset.IsEnabled = visible; }
    private void UpdateGainText() => GainText.Text = GainSlider.Value.ToString("+0.#;-0.#;0") + " dB";
    private void UpdateSoloColor() => SoloButton.Background = new Microsoft.UI.Xaml.Media.SolidColorBrush(Microsoft.UI.ColorHelper.FromArgb(255, IsSolo ? (byte)48 : (byte)42, IsSolo ? (byte)113 : (byte)53, IsSolo ? (byte)96 : (byte)68));
    private void GainChangedInternal(object sender, RangeBaseValueChangedEventArgs e) { if (!ready || updating) return; UpdateGainText(); GainChanged?.Invoke(this); }
    private void SoloChangedInternal(object sender, RoutedEventArgs e) { if (!ready || updating) return; UpdateSoloColor(); SoloChanged?.Invoke(this); }
    private void ClearClip(object sender, RoutedEventArgs e) => ClipClearRequested?.Invoke(this);
    private void ResizeTrack(object sender, SizeChangedEventArgs e) { if (Fill is not null) SetLevel(level); }
    internal void TestGain(double db) => GainSlider.Value = db;
    internal void TestSolo(bool solo) => SoloButton.IsChecked = solo;
    internal void TestClearClip() => ClearClip(ClipReset, new RoutedEventArgs());
}
