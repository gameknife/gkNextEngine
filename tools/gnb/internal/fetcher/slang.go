package fetcher

import (
	"fmt"
	"os"
	"path/filepath"
	"runtime"
	"strings"

	"github.com/gameknife/gknextrenderer/tools/gnb/internal/config"
	"github.com/gameknife/gknextrenderer/tools/gnb/internal/console"
)

type slangDownloadSpec struct {
	Version  string
	Platform string
	Ext      string
	URL      string
	SHA256   string
}

// slangPlatform maps a host to the suffix Slang release archives are published under.
func slangPlatform(goos string, goarch string) (platform string, ext string, err error) {
	var osName string
	switch goos {
	case "windows":
		osName, ext = "windows", "zip"
	case "linux":
		osName, ext = "linux", "tar.gz"
	case "darwin":
		osName, ext = "macos", "tar.gz"
	default:
		return "", "", fmt.Errorf("no Slang release is published for %s/%s", goos, goarch)
	}
	switch goarch {
	case "amd64":
		return osName + "-x86_64", ext, nil
	case "arm64":
		return osName + "-aarch64", ext, nil
	}
	return "", "", fmt.Errorf("no Slang release is published for %s/%s", goos, goarch)
}

func resolveSlangDownloadSpec(slang config.SlangConfig, goos string, goarch string) (slangDownloadSpec, error) {
	spec := slangDownloadSpec{Version: slang.Version}
	platform, ext, err := slangPlatform(goos, goarch)
	if err != nil {
		return spec, err
	}
	spec.Platform = platform
	spec.Ext = ext

	digest := strings.ToLower(strings.TrimSpace(slang.SHA256[platform]))
	digest = strings.TrimPrefix(digest, "sha256:")
	if digest == "" {
		return spec, fmt.Errorf(
			"gnb.toml [external.slang.sha256] has no digest for %s; add the release asset's sha256 before installing Slang %s here",
			platform, slang.Version)
	}
	spec.SHA256 = digest
	spec.URL = strings.NewReplacer(
		"{version}", slang.Version,
		"{platform}", platform,
		"{ext}", ext,
	).Replace(slang.URLTemplate)
	return spec, nil
}

func slangcName(goos string) string {
	if goos == "windows" {
		return "slangc.exe"
	}
	return "slangc"
}

// EnsureSlang installs the Slang release pinned in gnb.toml under external/slang/<version> and
// records it in external/slang/.current_version, which cmake/SetupVulkan.cmake reads to prefer
// this slangc over the Vulkan SDK's. With no version pinned it does nothing.
func EnsureSlang(repoRoot string, cfg config.Config) error {
	slang := cfg.External.Slang
	if slang.Version == "" {
		return nil
	}

	installBase := filepath.Join(repoRoot, filepath.FromSlash(config.SlangRoot))
	versionRoot := filepath.Join(installBase, slang.Version)
	if fileExists(filepath.Join(versionRoot, "bin", slangcName(runtime.GOOS))) {
		return writeCurrentSlangVersion(installBase, slang.Version)
	}

	spec, err := resolveSlangDownloadSpec(slang, runtime.GOOS, runtime.GOARCH)
	if err != nil {
		return err
	}
	if err := os.MkdirAll(installBase, 0o755); err != nil {
		return err
	}

	archive := filepath.Join(repoRoot, "external", ".download-"+filepath.Base(spec.URL))
	if err := Download(spec.URL, archive); err != nil {
		return err
	}
	defer os.Remove(archive)

	actual, err := fileSHA256(archive)
	if err != nil {
		return err
	}
	if !strings.EqualFold(actual, spec.SHA256) {
		return fmt.Errorf("Slang %s checksum mismatch for %s: expected %s, got %s",
			spec.Version, spec.Platform, spec.SHA256, actual)
	}

	// Extract beside the final directory and rename into place, so an interrupted install never
	// leaves a half-populated version directory that the sentinel check above would accept.
	stage := versionRoot + ".partial"
	if err := os.RemoveAll(stage); err != nil {
		return err
	}
	if spec.Ext == "zip" {
		err = unzip(archive, stage)
	} else {
		err = untar(archive, stage, true)
	}
	if err != nil {
		_ = os.RemoveAll(stage)
		return err
	}
	if !fileExists(filepath.Join(stage, "bin", slangcName(runtime.GOOS))) {
		_ = os.RemoveAll(stage)
		return fmt.Errorf("Slang archive %s has no bin/%s", filepath.Base(spec.URL), slangcName(runtime.GOOS))
	}
	if err := os.RemoveAll(versionRoot); err != nil {
		return err
	}
	if err := os.Rename(stage, versionRoot); err != nil {
		return err
	}

	console.Info("installed Slang %s (%s)", spec.Version, spec.Platform)
	return writeCurrentSlangVersion(installBase, spec.Version)
}

// writeCurrentSlangVersion leaves an unchanged file untouched: CMake lists it as a configure
// dependency, and rewriting it on every build would reconfigure every build.
func writeCurrentSlangVersion(installBase string, version string) error {
	path := filepath.Join(installBase, ".current_version")
	content := []byte(version + "\n")
	if existing, err := os.ReadFile(path); err == nil && string(existing) == string(content) {
		return nil
	}
	return os.WriteFile(path, content, 0o644)
}
