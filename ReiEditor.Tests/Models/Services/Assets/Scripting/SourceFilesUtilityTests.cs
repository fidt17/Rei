using ReiEditor.Models.Services.Assets.Scripting;
using ReiEditor.Models.Services.Assets.Scripting.Serialization.Types;
using ReiEditor.Models.Services.Engine.Settings;
using ReiEditor.Tests.Infrastructure.Fixtures;
using ReiEditor.Tests.Infrastructure.TestDoubles;

namespace ReiEditor.Tests.Models.Services.Assets.Scripting;

/// <summary>Verifies supported C++ reflection macro parsing across project and engine headers.</summary>
[Trait("Category", "FileSystem")]
[Trait("Area", "Assets")]
public sealed class SourceFilesUtilityTests : IDisposable
{
    /// <summary>Provides isolated engine paths required by source discovery.</summary>
    private sealed class TestEngineSettingsProvider(string enginePath, string? sourceIncludes = null) : IEngineSettingsProvider
    {
        public Task InitializeAsync() => Task.CompletedTask;
        public string GetEnginePath() => enginePath;
        public string GetEngineDebugIncludeDir() => enginePath;
        public string GetEngineReleaseIncludeDir() => enginePath;
        public string GetEngineSourceIncludes() => sourceIncludes ?? enginePath;
        public string GetEngineResourcesDir() => Path.Combine(enginePath, "Resources");
        public string GetEngineBehavioursDir() => Path.Combine(enginePath, "Behaviours");
        public string GetEngineVersion() => "test";
    }

    private readonly TemporaryProjectFixture _project = new();
    private readonly string _enginePath;
    private readonly TestLogger<SourceFilesUtility> _logger = new();
    private readonly SourceFilesUtility _utility;

    /// <summary>Creates isolated project and engine source roots.</summary>
    public SourceFilesUtilityTests()
    {
        _enginePath = _project.Directory.GetPath("Engine");
        Directory.CreateDirectory(_project.Resources.GetScriptsPath());
        Directory.CreateDirectory(_enginePath);
        _utility = new SourceFilesUtility(_project.Resources, new TestEngineSettingsProvider(_enginePath), _logger);
    }

    /// <summary>Parses namespace, template marker, supported property kinds, defaults, and editor visibility.</summary>
    [Fact]
    public void ParsesSerializableObjectProperties()
    {
        const string SOURCE = """
            namespace game {
            template<typename T>
            class Inventory {
                SERIALIZABLE_BODY(Inventory)
                SERIALIZE int Count = 7;
                HIDE_IN_EDITOR SERIALIZE rei::vector<AssetRef<Texture>> Icons;
                SERIALIZE game::Settings Config;
            };
            }
            """;

        Assert.True(_utility.TryGetSerializableObjectNameFrom(SOURCE, out var name, out var isTemplate));
        var properties = _utility.GetSerializedProperties(SOURCE);

        Assert.Equal("Inventory", name);
        Assert.True(isTemplate);
        Assert.Equal("game", SourceFilesUtility.GetObjectNamespaceFrom(SOURCE, "Inventory.h"));
        Assert.Equal(SerializedTypeEnum.Integer, properties["Count"].Type);
        Assert.Equal("7", properties["Count"].DefaultValue);
        Assert.Equal(SerializedTypeEnum.Collection, properties["Icons"].Type);
        Assert.Equal("AssetRef<Texture>", properties["Icons"].ItemSourceType);
        Assert.Equal("Texture", properties["Icons"].ItemTemplateTypeName);
        Assert.True(properties["Icons"].HideInEditor);
        Assert.Equal(SerializedTypeEnum.Custom, properties["Config"].Type);
    }

    [Fact]
    public void ReadsBaseFieldsAlongsideConcreteBehaviourFields()
    {
        var path = Path.Combine(_enginePath, "BoxCollider.h");
        File.WriteAllText(Path.Combine(_enginePath, "Collider.h"), "class Collider { SERIALIZE bool _isTrigger = false; };");
        const string SOURCE = "class BoxCollider : public Collider { BEHAVIOUR_BODY_WITH_BASE(BoxCollider, Collider) SERIALIZE float _size = 1; };";

        var properties = _utility.GetBehaviourProperties(SOURCE, path);

        Assert.Equal(new[] { "_size", "_isTrigger" }, properties.Keys);
        Assert.Equal(SerializedTypeEnum.Boolean, properties["_isTrigger"].Type);
        Assert.Equal("false", properties["_isTrigger"].DefaultValue);
    }

    /// <summary>Separate block comments hide only their own contents and preserve code between them.</summary>
    [Fact]
    public void RemovesSeparateBlockCommentsWithoutConsumingInterveningProperties()
    {
        const string SOURCE = """
            /* SERIALIZE int HiddenOne; */
            SERIALIZE int VisibleOne;
            /* SERIALIZE int HiddenTwo; */
            SERIALIZE float VisibleTwo;
            """;

        var properties = _utility.GetSerializedProperties(SOURCE);

        Assert.Equal(new[] { "VisibleOne", "VisibleTwo" }, properties.Keys);
    }

    /// <summary>Block comments behave as whitespace and do not join adjacent source tokens.</summary>
    [Theory]
    [InlineData("SERIALIZE int/**/Count;", "Count")]
    [InlineData("SERIALIZE int/* explanation */Count;", "Count")]
    [InlineData("/**/ SERIALIZE int Count; /**/", "Count")]
    [InlineData("/* first */\nSERIALIZE int Count;\n/* second */", "Count")]
    public void BlockCommentsPreservePropertyTokens(string source, string expectedName)
    {
        var property = Assert.Single(_utility.GetSerializedProperties(source));

        Assert.Equal(expectedName, property.Key);
        Assert.Equal(SerializedTypeEnum.Integer, property.Value.Type);
    }

    /// <summary>Comment markers inside ordinary, prefixed and raw string literals remain part of the default text.</summary>
    [Theory]
    [InlineData("\"https://host/path\"")]
    [InlineData("\"/*keep*/\"")]
    [InlineData("\"quote\\\"//keep\"")]
    [InlineData("u8\"https://host/path\"")]
    [InlineData("R\"(/*keep*///keep)\"")]
    [InlineData("R\"tag(a\"//b/*c*/d)tag\"")]
    public void CommentMarkersInsideStringDefaultsRemainUnchanged(string literal)
    {
        var source = $"SERIALIZE string Text = {literal}; /* removed */\nSERIALIZE int Count;";

        var properties = _utility.GetSerializedProperties(source);

        Assert.Equal(new[] { "Text", "Count" }, properties.Keys);
        Assert.Equal(literal, properties["Text"].DefaultValue);
        Assert.Equal(SerializedTypeEnum.String, properties["Text"].Type);
        Assert.Equal(SerializedTypeEnum.Integer, properties["Count"].Type);
    }

    /// <summary>Character literals and numeric digit separators do not hide subsequent real comments from removal.</summary>
    [Theory]
    [InlineData("'/'")]
    [InlineData("'//'")]
    [InlineData("L'/*'")]
    [InlineData("u8'a'")]
    [InlineData("'\\''")]
    [InlineData("1'000")]
    [InlineData("0xAB'CD")]
    public void NonStringLiteralSyntaxDoesNotConsumeFollowingComments(string literal)
    {
        var source = $"auto ignored = {literal}; // SERIALIZE int Hidden;\nSERIALIZE int Visible;";

        Assert.Equal("Visible", Assert.Single(_utility.GetSerializedProperties(source)).Key);
    }

    /// <summary>Keyword-adjacent character literals and digit separators do not preserve intervening real comments.</summary>
    [Theory]
    [InlineData("char Value() { return'/'; }")]
    [InlineData("auto value = 1'000;")]
    [InlineData("auto value = 0xAB'CD;")]
    [InlineData("auto value = 0b10'01;")]
    [InlineData("auto value = 1.2'34;")]
    public void LiteralBeforeCommentDoesNotConsumeLaterCharacterLiteral(string declaration)
    {
        var source = $"{declaration} // SERIALIZE int Hidden;\nchar marker = 'x';\nSERIALIZE int Visible;";

        Assert.Equal("Visible", Assert.Single(_utility.GetSerializedProperties(source)).Key);
    }

    /// <summary>Removing multiline comments preserves line boundaries used by editor visibility annotations.</summary>
    [Theory]
    [InlineData("\n")]
    [InlineData("\r\n")]
    public void MultilineCommentPreservesAnnotationLineBoundaries(string newline)
    {
        var source = $"HIDE_IN_EDITOR /* comment{newline}continued */ SERIALIZE int Visible;";

        var property = Assert.Single(_utility.GetSerializedProperties(source)).Value;

        Assert.False(property.HideInEditor);
    }

    /// <summary>Line and block comments at end of file hide declarations while preserving preceding requirements.</summary>
    [Theory]
    [InlineData("// REQUIRE_COMPONENT(Hidden)")]
    [InlineData("/**/")]
    [InlineData("/* REQUIRE_COMPONENT(Hidden) */")]
    public void TrailingCommentsDoNotAddRequiredComponents(string trailingComment)
    {
        var source = $"REQUIRE_COMPONENT(Visible) {trailingComment}";

        Assert.Equal(new[] { "Visible" }, _utility.GetRequiredComponentNames(source));
    }

    /// <summary>Required component names are trimmed, namespace-normalized, deduplicated, and placeholder-free.</summary>
    [Fact]
    public void ParsesNormalizedUniqueRequiredComponents()
    {
        const string SOURCE = """
            REQUIRE_COMPONENT( game::Transform )
            REQUIRE_COMPONENT(Transform)
            REQUIRE_COMPONENT(COMPONENT_NAME)
            // REQUIRE_COMPONENT(Hidden)
            """;

        Assert.Equal(new[] { "Transform" }, _utility.GetRequiredComponentNames(SOURCE));
    }

    /// <summary>Enum parser applies explicit positive values and continues implicit numbering.</summary>
    [Fact]
    public void ProcessesSerializableEnumValues()
    {
        WriteHeader(_project.Resources.GetScriptsPath("State.h"), "SERIALIZABLE_ENUM(State) { Idle, Running = 4, Paused };");

        var result = _utility.ProcessFiles();
        var parsedEnum = Assert.Single(result.SerializableEnums);

        Assert.True(_utility.AreSourceFilesValid);
        Assert.Equal(new Dictionary<string, int> { ["Idle"] = 0, ["Running"] = 4, ["Paused"] = 5 }, parsedEnum.Options);
    }

    /// <summary>One malformed header marks source invalid while later valid headers still contribute definitions.</summary>
    [Fact]
    public void ContinuesProcessingAfterHeaderParseFailure()
    {
        WriteHeader(_project.Resources.GetScriptsPath("Broken.h"), "SERIALIZABLE_BODY(Broken)\nSERIALIZE int MissingSemicolon");
        WriteHeader(Path.Combine(_enginePath, "Good.h"), "SERIALIZABLE_BODY(Good)\nSERIALIZE bool Enabled;");

        var result = _utility.ProcessFiles();

        Assert.False(_utility.AreSourceFilesValid);
        Assert.Contains(result.SerializableObjects, item => item.ObjectName == "Good");
        Assert.Contains(_logger.Entries, entry => entry.Message.Contains("Broken.h"));
    }

    /// <summary>Multiple serializable enums in one header reject that header without stopping other files.</summary>
    [Fact]
    public void RejectsMultipleEnumsInOneHeader()
    {
        WriteHeader(_project.Resources.GetScriptsPath("Enums.h"), "SERIALIZABLE_ENUM(First) { A }; SERIALIZABLE_ENUM(Second) { B };");

        var result = _utility.ProcessFiles();

        Assert.False(_utility.AreSourceFilesValid);
        Assert.Empty(result.SerializableEnums);
    }

    /// <summary>Writes source text under an owned temporary root.</summary>
    [Fact]
    public void SourceDiscoveryExcludesFixtureAndBuildOutputOutsideConfiguredIncludes()
    {
        var sourceRoot = Path.Combine(_enginePath, "src");
        const string CONFIG = "DATA_ASSET_BODY(Config)\nSERIALIZE float Value;";
        const string MODE = "SERIALIZABLE_ENUM(Mode) { First, Second };";
        WriteHeader(_project.Resources.GetScriptsPath("Config.h"), CONFIG);
        WriteHeader(_project.Resources.GetScriptsPath("Mode.h"), MODE);
        WriteHeader(Path.Combine(sourceRoot, "Core.h"), "SERIALIZABLE_BODY(Core)\nSERIALIZE bool Enabled;");
        foreach (var excludedRoot in new[] { "Tests/Fixtures", "Tests/bin" })
        {
            WriteHeader(Path.Combine(_enginePath, excludedRoot, "Config.h"), CONFIG);
            WriteHeader(Path.Combine(_enginePath, excludedRoot, "Mode.h"), MODE);
        }
        var utility = new SourceFilesUtility(_project.Resources, new TestEngineSettingsProvider(_enginePath, ";" + sourceRoot + ";"), _logger);

        var result = utility.ProcessFiles();

        Assert.True(utility.AreSourceFilesValid);
        Assert.Equal(2, result.SerializableObjects.Count);
        Assert.Single(result.DataAssetDeclarations);
        Assert.Single(result.SerializableEnums);
        Assert.Empty(_logger.Entries);
    }

    [Fact]
    public void OverlappingSourceRootsReadEachHeaderOnce()
    {
        var scripts = _project.Resources.GetScriptsPath();
        WriteHeader(Path.Combine(scripts, "Config.h"), "DATA_ASSET_BODY(Config)\nSERIALIZE float Value;");
        WriteHeader(Path.Combine(scripts, "Nested", "Mode.h"), "SERIALIZABLE_ENUM(Mode) { First, Second };");
        var includes = string.Join(";", scripts, Path.Combine(scripts, "Nested"), Path.Combine(scripts, "."));
        var utility = new SourceFilesUtility(_project.Resources, new TestEngineSettingsProvider(_enginePath, includes), _logger);

        var result = utility.ProcessFiles();

        Assert.Single(result.SerializableObjects);
        Assert.Single(result.DataAssetDeclarations);
        Assert.Single(result.SerializableEnums);
        Assert.Empty(_logger.Entries);
    }

    [Fact]
    public void DistinctHeadersWithDuplicateTypeNamesStillReportErrors()
    {
        const string SOURCE = "DATA_ASSET_BODY(Config)\nSERIALIZE float Value;";
        WriteHeader(_project.Resources.GetScriptsPath("Config.h"), SOURCE);
        WriteHeader(Path.Combine(_enginePath, "Other.h"), SOURCE);

        var result = _utility.ProcessFiles();

        Assert.Single(result.SerializableObjects);
        Assert.Contains(_logger.Entries, entry => entry.Message.Contains("Found multiple serializable objects with same name: Config"));
    }

    private static void WriteHeader(string path, string source)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        File.WriteAllText(path, source);
    }

    /// <summary>Deletes isolated source roots.</summary>
    public void Dispose() => _project.Dispose();
}
