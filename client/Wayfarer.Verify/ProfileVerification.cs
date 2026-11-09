using System.IO;
using Wayfarer.Core;

namespace Wayfarer.Verify;

public static class ProfileVerification
{
    public static void Run(string root)
    {
        string output = Path.Combine(root, "build", "profile-verification", Guid.NewGuid().ToString("N"));
        var fresh = new Profiles(output);
        UnitTests.Check(fresh.Data.Characters.Count == 1, "Expected one reconstructed default profile");
        var reconstructed = fresh.Server(fresh.Data.Characters[0]);
        UnitTests.Check(reconstructed.Host == "127.0.0.1" && reconstructed.Port == 2323 &&
                        reconstructed.Encoding == "cp437", "Wrong reconstructed endpoint");
        UnitTests.Check(reconstructed.AccountPrompt == "Account name:" &&
                        reconstructed.PasswordPrompt == "Password:", "Wrong reconstructed login prompts");
        UnitTests.Check(fresh.Data.Characters.All(c => c.Account.Length == 0 &&
                                                       c.CharacterReply.Length == 0),
                        "Defaults contain login data");
        // Existing installations retain IDs (credential/atlas keys), order and custom values.
        var existing = fresh.Data.Servers[0]; existing.Host = "saved.example"; existing.Port = 4000;
        fresh.Data.Characters[0].Name = "Existing character"; fresh.Save();
        string path = Path.Combine(output, "profiles.json"), before = File.ReadAllText(path);
        var loaded = new Profiles(output);
        UnitTests.Check(File.ReadAllText(path) == before &&
                        loaded.Data.Servers.Single().Id == existing.Id,
                        "Existing profiles were modified");
        UnitTests.Check(loaded.Data.Servers.Single().Port == 4000, "Custom endpoint was lost");
        Console.WriteLine("PASS fresh reconstructed defaults and unchanged existing profiles: " + output);
    }
}
