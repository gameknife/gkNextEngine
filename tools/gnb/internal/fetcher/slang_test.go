package fetcher

import (
	"os"
	"path/filepath"
	"regexp"
	"strings"
	"testing"

	"github.com/gameknife/gknextrenderer/tools/gnb/internal/config"
)

func TestSlangPlatform(t *testing.T) {
	cases := []struct {
		goos, goarch, platform, ext string
	}{
		{"windows", "amd64", "windows-x86_64", "zip"},
		{"windows", "arm64", "windows-aarch64", "zip"},
		{"linux", "amd64", "linux-x86_64", "tar.gz"},
		{"linux", "arm64", "linux-aarch64", "tar.gz"},
		{"darwin", "arm64", "macos-aarch64", "tar.gz"},
		{"darwin", "amd64", "macos-x86_64", "tar.gz"},
	}
	for _, c := range cases {
		platform, ext, err := slangPlatform(c.goos, c.goarch)
		if err != nil || platform != c.platform || ext != c.ext {
			t.Errorf("slangPlatform(%s, %s) = %q, %q, %v; want %q, %q", c.goos, c.goarch, platform, ext, err, c.platform, c.ext)
		}
	}
	if _, _, err := slangPlatform("freebsd", "amd64"); err == nil {
		t.Error("expected an error for a host without a Slang release")
	}
}

func TestResolveSlangDownloadSpec(t *testing.T) {
	slang := config.SlangConfig{
		Version:     "2026.23.1",
		URLTemplate: "https://github.com/shader-slang/slang/releases/download/v{version}/slang-{version}-{platform}.{ext}",
		SHA256:      map[string]string{"linux-x86_64": " SHA256:ABCDEF "},
	}
	spec, err := resolveSlangDownloadSpec(slang, "linux", "amd64")
	if err != nil {
		t.Fatal(err)
	}
	wantURL := "https://github.com/shader-slang/slang/releases/download/v2026.23.1/slang-2026.23.1-linux-x86_64.tar.gz"
	if spec.URL != wantURL {
		t.Errorf("URL = %q, want %q", spec.URL, wantURL)
	}
	if spec.SHA256 != "abcdef" {
		t.Errorf("SHA256 = %q, want the normalised digest", spec.SHA256)
	}

	if _, err := resolveSlangDownloadSpec(slang, "windows", "amd64"); err == nil ||
		!strings.Contains(err.Error(), "windows-x86_64") {
		t.Errorf("a platform without a pinned digest must be refused by name, got %v", err)
	}
}

// The repository's own pin must cover every platform a developer or CI runner builds on, with a
// well-formed digest; a typo here would otherwise surface only on that platform's next setup.
func TestRepositorySlangPinCoversEveryPlatform(t *testing.T) {
	repoRoot, err := filepath.Abs(filepath.Join("..", "..", "..", ".."))
	if err != nil {
		t.Fatal(err)
	}
	if _, err := os.Stat(filepath.Join(repoRoot, "gnb.toml")); err != nil {
		t.Skip("gnb.toml not found from the test directory")
	}
	cfg, err := config.Load(repoRoot)
	if err != nil {
		t.Fatal(err)
	}
	if cfg.External.Slang.Version == "" {
		t.Skip("Slang is not pinned")
	}
	hex := regexp.MustCompile(`^[0-9a-f]{64}$`)
	for _, platform := range []string{
		"windows-x86_64", "windows-aarch64", "linux-x86_64", "linux-aarch64", "macos-aarch64", "macos-x86_64",
	} {
		digest := cfg.External.Slang.SHA256[platform]
		if !hex.MatchString(digest) {
			t.Errorf("gnb.toml [external.slang.sha256].%s = %q, want a lowercase sha256", platform, digest)
		}
	}
}
