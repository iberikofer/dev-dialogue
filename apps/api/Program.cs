using System.Text;
using System.Security.Claims;
using DevDialogue.Api.Data;
using DevDialogue.Api.Models.Entities;
using DevDialogue.Api.Services.AI;
using Microsoft.AspNetCore.Authentication.JwtBearer;
using Microsoft.EntityFrameworkCore;
using Microsoft.IdentityModel.Tokens;
using Microsoft.OpenApi.Models;
using Microsoft.AspNetCore.Mvc;

var builder = WebApplication.CreateBuilder(args);

// Optional local dev configuration override (gitignored)
builder.Configuration.AddJsonFile("appsettings.Local.json", optional: true, reloadOnChange: true);

// Load .env if present (checks apps/api/.env and workspace root .env)
var envCandidates = new[]
{
    Path.Combine(builder.Environment.ContentRootPath, ".env"),
    Path.Combine(builder.Environment.ContentRootPath, "..", "..", ".env")
};
foreach (var envPath in envCandidates)
{
    if (File.Exists(envPath))
    {
        foreach (var line in File.ReadAllLines(envPath))
        {
            var trimmed = line.Trim();
            if (string.IsNullOrWhiteSpace(trimmed) || trimmed.StartsWith("#")) continue;
            var parts = trimmed.Split('=', 2);
            if (parts.Length == 2 && string.IsNullOrEmpty(Environment.GetEnvironmentVariable(parts[0].Trim())))
            {
                Environment.SetEnvironmentVariable(parts[0].Trim(), parts[1].Trim().Trim('"'));
            }
        }
        break;
    }
}

// Dynamic PORT binding for cloud container environments
var renderPort = Environment.GetEnvironmentVariable("PORT");
if (!string.IsNullOrWhiteSpace(renderPort))
{
    builder.WebHost.UseUrls($"http://0.0.0.0:{renderPort}");
}

// Database Configuration (PostgreSQL with in-memory fallback, plus runtime encrypted SQLite switch)
SqliteMirrorExtensions.EnsureSqlCipherInitialized();
var connectionString = builder.Configuration.GetConnectionString("DefaultConnection")
                    ?? Environment.GetEnvironmentVariable("CONNECTION_STRING");

var sqliteFilePath = SqliteMirrorExtensions.GetSqliteCopyPath(builder.Environment.ContentRootPath);
var initialSqliteConn = SqliteMirrorExtensions.BuildEncryptedSqliteConnectionString(
    builder.Configuration,
    builder.Environment.ContentRootPath,
    connectionString);

builder.Services.AddSingleton(new DatabaseModeState(
    SqliteMirrorExtensions.ShouldUseSqlite(builder.Configuration, connectionString),
    sqliteFilePath,
    initialSqliteConn));

builder.Services.AddDbContext<AppDbContext>((sp, options) =>
{
    var modeState = sp.GetRequiredService<DatabaseModeState>();
    if (modeState.UseSqlite)
    {
        options.UseSqlite(modeState.SqliteConnectionString);
        return;
    }

    var isPostgresConfigured = !string.IsNullOrWhiteSpace(connectionString)
                            && (connectionString.Contains("Host=", StringComparison.OrdinalIgnoreCase)
                             || connectionString.Contains("Server=", StringComparison.OrdinalIgnoreCase));

    if (isPostgresConfigured)
    {
        options.UseNpgsql(connectionString);
    }
    else
    {
        options.UseInMemoryDatabase("DevDialogueDevDb");
    }
});

// AI Service Registration (Runtime-switchable: Cloud OpenAI-compatible, Local Ollama, or Mock)
builder.Services.AddSingleton<AiRuntimeModeState>();
builder.Services.AddSingleton<UserProfileService>();
builder.Services.AddSingleton<LocalModelManager>();
builder.Services.AddSingleton<AvatarSpeechService>();
builder.Services.AddSingleton<ParakeetSpeechToTextService>();
// Prompts for the model, read once from Prompts/*.md next to the API (see Prompts/README.md)
builder.Services.AddSingleton(sp => PromptLibrary.Load(sp.GetRequiredService<ILogger<PromptLibrary>>()));
builder.Services.AddHttpClient<OllamaAiService>();
builder.Services.AddTransient<IAiService, RuntimeAiServiceRouter>();

// Supabase JWT Authentication
var supabaseUrl = builder.Configuration["Supabase:Url"] 
                  ?? Environment.GetEnvironmentVariable("SUPABASE_URL");

if (string.IsNullOrWhiteSpace(supabaseUrl))
{
    throw new Exception("Supabase:Url is missing in configuration.");
}

var allowLocalGuestEnabled = builder.Configuration.GetValue<bool>("Auth:AllowLocalGuest", false);
var allowDevTokensEnabled = builder.Environment.IsDevelopment()
                            && builder.Configuration.GetValue<bool>("Auth:AllowDevTokens", false);

builder.Services.AddAuthentication(options =>
    {
        options.DefaultAuthenticateScheme = JwtBearerDefaults.AuthenticationScheme;
        options.DefaultChallengeScheme = JwtBearerDefaults.AuthenticationScheme;
    })
    .AddJwtBearer(options =>
    {
        options.RequireHttpsMetadata = false;
        options.SaveToken = true;
    
        // Automatically fetch public keys (JWKS) from Supabase
        options.Authority = $"{supabaseUrl}/auth/v1";
    
        options.TokenValidationParameters = new TokenValidationParameters
        {
            ValidateIssuer = true,
            ValidIssuer = $"{supabaseUrl}/auth/v1",
            ValidateAudience = true,
            ValidAudience = "authenticated", // Standard Supabase audience
            ValidateIssuerSigningKey = true,
            ValidateLifetime = true,
            ClockSkew = TimeSpan.Zero
        };

        options.Events = new JwtBearerEvents
        {
            OnMessageReceived = context =>
            {
                var authHeader = context.Request.Headers.Authorization.ToString();
                var remoteIp = context.HttpContext.Connection.RemoteIpAddress;
                var isLoopback = remoteIp != null && System.Net.IPAddress.IsLoopback(remoteIp);
                var hasForwardedHeaders = context.Request.Headers.ContainsKey("X-Forwarded-For")
                                          || context.Request.Headers.ContainsKey("Forwarded");

                // Allow local desktop guest requests only when explicitly enabled, on direct loopback,
                // without proxy forwarding headers, and without an Authorization header.
                var allowLocalGuest = allowLocalGuestEnabled
                                      && isLoopback
                                      && !hasForwardedHeaders
                                      && string.IsNullOrEmpty(authHeader);
                var allowDevToken = allowDevTokensEnabled && (
                    authHeader.StartsWith("Bearer dev", StringComparison.OrdinalIgnoreCase) ||
                    authHeader.StartsWith("Bearer test", StringComparison.OrdinalIgnoreCase) ||
                    authHeader.Contains("mock-dev-jwt-token"));

                if (allowLocalGuest || allowDevToken)
                {
                    var role = allowLocalGuest ? "user" : "admin";
                    var email = allowLocalGuest ? "guest@devdialogue.local" : "demo@devdialogue.io";
                    var claims = new[]
                    {
                        new Claim(ClaimTypes.NameIdentifier, "00000000-0000-0000-0000-000000000001"),
                        new Claim("sub", "00000000-0000-0000-0000-000000000001"),
                        new Claim(ClaimTypes.Email, email),
                        new Claim("email", email),
                        new Claim(ClaimTypes.Role, role),
                        new Claim("role", role),
                        new Claim("aud", "authenticated")
                    };
                    var identity = new ClaimsIdentity(claims, allowLocalGuest ? "LocalGuest" : "DevMock");
                    context.Principal = new ClaimsPrincipal(identity);
                    context.Success();
                }
                return Task.CompletedTask;
            }
        };
    });

builder.Services.AddAuthorization(options =>
{
    options.FallbackPolicy = new Microsoft.AspNetCore.Authorization.AuthorizationPolicyBuilder()
        .RequireAuthenticatedUser()
        .Build();
});

// CORS Policy
var allowedOrigins = (builder.Configuration["Cors:AllowedOrigins"] ?? "http://localhost:3000")
    .Split(',', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries);

builder.Services.AddCors(options =>
{
    options.AddPolicy("AllowFrontend", policy =>
    {
        var configuredFrontend = Environment.GetEnvironmentVariable("FRONTEND_URL");
        var origins = new List<string>
        {
            "http://localhost:3000",
            "http://127.0.0.1:3000",
            "https://*.vercel.app",
            "https://*.onrender.com"
        };

        if (!string.IsNullOrWhiteSpace(configuredFrontend))
        {
            origins.Add(configuredFrontend.TrimEnd('/'));
        }

        policy.WithOrigins(origins.ToArray())
              .SetIsOriginAllowedToAllowWildcardSubdomains()
              .AllowAnyHeader()
              .AllowAnyMethod()
              .AllowCredentials();
    });
});

// Controllers, MemoryCache & Swagger
builder.Services.AddMemoryCache();
builder.Services.AddSingleton<DevDialogue.Api.Controllers.LeaderboardCacheState>();
builder.Services.AddControllers();

// Custom validation error response format
builder.Services.Configure<ApiBehaviorOptions>(options =>
{
    options.InvalidModelStateResponseFactory = context =>
    {
        var errors = context.ModelState
            .Where(e => e.Value?.Errors.Count > 0)
            .ToDictionary(
                kvp => kvp.Key,
                kvp => kvp.Value!.Errors.Select(er => er.ErrorMessage).ToArray()
            );

        var details = context.ModelState
            .Where(e => e.Value?.Errors.Count > 0)
            .SelectMany(kvp => kvp.Value!.Errors.Select(er => new
            {
                field = kvp.Key,
                rule = string.IsNullOrWhiteSpace(er.ErrorMessage) ? "invalid_value" : er.ErrorMessage
            }))
            .ToArray();

        return new BadRequestObjectResult(new
        {
            error = "Validation failed",
            code = "VALIDATION_ERROR",
            errors,
            details
        });
    };
});

builder.Services.AddEndpointsApiExplorer();

builder.Services.AddSwaggerGen(c =>
{
    c.SwaggerDoc("v1", new OpenApiInfo
    {
        Title = "Dev Dialogue API",
        Version = "v1",
        Description = "AI Interview Simulator Backend API for Dev Dialogue"
    });

    c.AddSecurityDefinition("Bearer", new OpenApiSecurityScheme
    {
        Description = "JWT Authorization header using the Bearer scheme. Example: 'Bearer {token}'",
        Name = "Authorization",
        In = ParameterLocation.Header,
        Type = SecuritySchemeType.Http,
        Scheme = "Bearer"
    });

    c.AddSecurityRequirement(new OpenApiSecurityRequirement
    {
        {
            new OpenApiSecurityScheme
            {
                Reference = new OpenApiReference
                {
                    Type = ReferenceType.SecurityScheme,
                    Id = "Bearer"
                }
            },
            Array.Empty<string>()
        }
    });
});

var app = builder.Build();

if (!app.Environment.IsDevelopment() && allowLocalGuestEnabled)
{
    app.Logger.LogWarning("Auth:AllowLocalGuest is enabled in non-Development environment ({Environment}). Disable it in production.", app.Environment.EnvironmentName);
}

// Middleware Pipeline
app.UseExceptionHandler(errorApp =>
{
    errorApp.Run(async context =>
    {
        context.Response.StatusCode = StatusCodes.Status500InternalServerError;
        context.Response.ContentType = "application/json";
        await context.Response.WriteAsJsonAsync(new { error = "Internal server error", code = "INTERNAL_ERROR" });
    });
});

if (app.Environment.IsDevelopment() || builder.Configuration.GetValue<bool>("Swagger:Enabled"))
{
    app.UseSwagger();
    app.UseSwaggerUI(c =>
    {
        c.SwaggerEndpoint("/swagger/v1/swagger.json", "Dev Dialogue API v1");
        c.RoutePrefix = "swagger";
    });
}

app.UseCors("AllowFrontend");

// Read the prompts now, so the log says at start where they came from
app.Services.GetRequiredService<PromptLibrary>();

// Serve embedded 3D Avatar assets from "3D Face Import/" at /avatar when present
var avatarRoot = app.Services.GetRequiredService<AvatarSpeechService>().AvatarRootPath;
if (!string.IsNullOrEmpty(avatarRoot) && Directory.Exists(avatarRoot))
{
    var avatarMimeTypes = new Microsoft.AspNetCore.StaticFiles.FileExtensionContentTypeProvider();
    avatarMimeTypes.Mappings[".glb"] = "model/gltf-binary";
    avatarMimeTypes.Mappings[".gltf"] = "model/gltf+json";
    app.UseStaticFiles(new StaticFileOptions
    {
        FileProvider = new Microsoft.Extensions.FileProviders.PhysicalFileProvider(avatarRoot),
        RequestPath = "/avatar",
        ContentTypeProvider = avatarMimeTypes,
        ServeUnknownFileTypes = false
    });
}

app.UseAuthentication();
app.UseAuthorization();

app.MapControllers();
app.MapSqliteCopyEndpoints();

// Seed Initial Data (if QuestionBank is empty)
using (var scope = app.Services.CreateScope())
{
    var modeState = scope.ServiceProvider.GetRequiredService<DatabaseModeState>();
    var db = scope.ServiceProvider.GetRequiredService<AppDbContext>();
    if (modeState.UseSqlite)
    {
        await db.Database.EnsureCreatedAsync();
        await SqliteMirrorExtensions.EnsureSqliteSchemaUpgradedAsync(db);
        app.Logger.LogInformation("Database mode: Encrypted SQLite ({SqliteFile})", modeState.SqliteFilePath);
    }
    else if (db.Database.IsNpgsql())
    {
        // The interview harness stores the adaptive-mode flag per interview.
        try
        {
            await db.Database.ExecuteSqlRawAsync(
                "ALTER TABLE public.interviews ADD COLUMN IF NOT EXISTS adaptive_mode boolean NULL DEFAULT false;");
            await db.Database.ExecuteSqlRawAsync(
                "ALTER TABLE public.interviews ADD COLUMN IF NOT EXISTS is_archived boolean NOT NULL DEFAULT false;");
            await db.Database.ExecuteSqlRawAsync(
                "ALTER TABLE public.interviews ADD COLUMN IF NOT EXISTS archived_at timestamptz NULL;");
            await db.Database.ExecuteSqlRawAsync(
                "ALTER TABLE public.users ADD COLUMN IF NOT EXISTS quiz_current_streak integer NOT NULL DEFAULT 0;");
            await db.Database.ExecuteSqlRawAsync(
                "ALTER TABLE public.users ADD COLUMN IF NOT EXISTS quiz_best_streak integer NOT NULL DEFAULT 0;");
            await db.Database.ExecuteSqlRawAsync(
                "ALTER TABLE public.users ADD COLUMN IF NOT EXISTS quiz_total_answers integer NOT NULL DEFAULT 0;");
            await db.Database.ExecuteSqlRawAsync(
                "ALTER TABLE public.users ADD COLUMN IF NOT EXISTS quiz_last_answered_date varchar(16) NULL;");
            await db.Database.ExecuteSqlRawAsync(@"
                CREATE TABLE IF NOT EXISTS public.user_achievements (
                    user_id uuid NOT NULL REFERENCES public.users(id) ON DELETE CASCADE,
                    achievement_id varchar(64) NOT NULL,
                    unlocked_at timestamptz NOT NULL DEFAULT now(),
                    PRIMARY KEY (user_id, achievement_id)
                );
                CREATE INDEX IF NOT EXISTS idx_user_achievements_id
                    ON public.user_achievements (achievement_id);");
        }
        catch (Exception ex)
        {
            app.Logger.LogWarning(ex, "Could not add interviews.adaptive_mode to the Postgres schema");
        }
    }

    var seedPool = DevDialogue.Api.Services.AI.QuestionBankSelector.BuildDefaultSeedQuestions();
    var seedTexts = seedPool.Select(s => s.QuestionText).ToList();
    var existingByText = await db.QuestionsBank
        .AsNoTracking()
        .Where(q => seedTexts.Contains(q.QuestionText))
        .Select(q => new { q.Id, q.QuestionText, q.ExpectedAnswer, q.Level })
        .ToListAsync();

    var addedOrUpdated = false;
    foreach (var seed in seedPool)
    {
        var match = existingByText.FirstOrDefault(q =>
            string.Equals(q.QuestionText, seed.QuestionText, StringComparison.OrdinalIgnoreCase));
        if (match == null)
        {
            db.QuestionsBank.Add(seed);
            addedOrUpdated = true;
        }
        else if (string.IsNullOrWhiteSpace(match.ExpectedAnswer)
                 || !string.Equals(match.Level, seed.Level, StringComparison.OrdinalIgnoreCase))
        {
            var tracked = new QuestionBank
            {
                Id = match.Id,
                ExpectedAnswer = match.ExpectedAnswer,
                Level = match.Level
            };
            db.QuestionsBank.Attach(tracked);
            if (string.IsNullOrWhiteSpace(match.ExpectedAnswer))
            {
                tracked.ExpectedAnswer = seed.ExpectedAnswer;
            }
            if (!string.Equals(match.Level, seed.Level, StringComparison.OrdinalIgnoreCase))
            {
                tracked.Level = seed.Level;
            }
            addedOrUpdated = true;
        }
    }

    if (addedOrUpdated)
    {
        await db.SaveChangesAsync();
    }

    var syncSqliteOnStartup = modeState.UseSqlite
                              || builder.Configuration.GetValue<bool>("SqliteMirror:SyncOnStartup", false);
    if (syncSqliteOnStartup)
    {
        await SqliteMirrorExtensions.SyncSqliteCopyAsync(db, modeState.SqliteConnectionString, modeState.SqliteFilePath);
    }
}

app.Lifetime.ApplicationStarted.Register(() =>
{
    var preloadLocalModels = builder.Configuration.GetValue<bool>(
        "AI:PreloadLocalModelsOnStartup",
        app.Environment.IsDevelopment());
    if (!preloadLocalModels)
    {
        return;
    }
    var modelManager = app.Services.GetRequiredService<LocalModelManager>();
    _ = modelManager.StartPreloadAsync();
    _ = modelManager.EnsureSttAutoReadyAsync();
});

app.Lifetime.ApplicationStopping.Register(() =>
{
    try
    {
        app.Services.GetRequiredService<LocalModelManager>()
            .UnloadModelAsync()
            .GetAwaiter()
            .GetResult();
    }
    catch
    {
        // Best-effort unload on API shutdown.
    }
});

app.Run();
