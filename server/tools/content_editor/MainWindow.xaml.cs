using System.Windows;
using Forms = System.Windows.Forms;

namespace MajorMUD.ContentEditor;

public partial class MainWindow : Window
{
    private MainViewModel ViewModel => (MainViewModel)DataContext;

    public MainWindow()
    {
        InitializeComponent();
        ViewModel.Status = "Choose the server's dats\\v1.11p folder to begin.";
    }

    private void OpenFolder_Click(object sender, RoutedEventArgs e)
    {
        using var dialog = new Forms.FolderBrowserDialog
        {
            Description = "Choose the MajorMUD SQLite data folder (usually dats\\v1.11p)",
            UseDescriptionForTitle = true
        };
        if (dialog.ShowDialog() != Forms.DialogResult.OK)
        {
            return;
        }
        try
        {
            ViewModel.OpenDirectory(dialog.SelectedPath);
        }
        catch (Exception exception)
        {
            System.Windows.MessageBox.Show(this, exception.Message, "Cannot open game data", MessageBoxButton.OK,
                                           MessageBoxImage.Error);
        }
    }

    private void ShowItems_Click(object sender, RoutedEventArgs e) => ViewModel.ShowKind(ContentKind.Item);

    private void ShowMonsters_Click(object sender, RoutedEventArgs e) => ViewModel.ShowKind(ContentKind.Monster);

    private void Revert_Click(object sender, RoutedEventArgs e) => ViewModel.RevertSelected();

    private void Save_Click(object sender, RoutedEventArgs e)
    {
        if (ViewModel.SelectedRecord is null)
        {
            return;
        }
        const string warning = "Confirm that wgserver is stopped. Saving writes only documented fields, " +
                               "preserves unknown bytes, and creates a timestamped backup.\n\nSave this record?";
        if (System.Windows.MessageBox.Show(this, warning, "Offline content edit", MessageBoxButton.YesNo,
                                           MessageBoxImage.Warning) != MessageBoxResult.Yes)
        {
            return;
        }
        try
        {
            ViewModel.SaveSelected();
            System.Windows.MessageBox.Show(this, "Saved. Restart wgserver to load this content.",
                                           "MajorMUD Content Editor", MessageBoxButton.OK, MessageBoxImage.Information);
        }
        catch (Exception exception)
        {
            System.Windows.MessageBox.Show(this, exception.Message, "Save failed", MessageBoxButton.OK,
                                           MessageBoxImage.Error);
        }
    }
}
