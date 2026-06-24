// Copyright 2026 The Dawn & Tint Authors
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are met:
//
//  1. Redistributions of source code must retain the above copyright notice, this
//     list of conditions and the following disclaimer.
//
//  2. Redistributions in binary form must reproduce the above copyright notice,
//     this list of conditions and the following disclaimer in the documentation
//     and/or other materials provided with the distribution.
//
//  3. Neither the name of the copyright holder nor the names of its
//     contributors may be used to endorse or promote products derived from
//     this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
// FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
// DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
// CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
// OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

package main

import (
	"bufio"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"maps"
	"os"
	"path/filepath"
	"regexp"
	"slices"
	"strconv"
	"strings"
	"sync"
	"time"

	"dawn.googlesource.com/dawn/tools/src/fileutils"
)

// CorpusDef defines the name and relative path of a fuzzer corpus.
type CorpusDef struct {
	Name string `json:"name"`
	Path string `json:"path"`
}

// DurationDef defines the configuration for a specific execution length.
// Seconds and Runs control the stopping criteria for a single fuzzer iteration and are mutually exclusive.
// Iterations provides an optional override for the experiment's default number of iterations.
type DurationDef struct {
	Seconds    *int `json:"seconds,omitempty"`
	Runs       *int `json:"runs,omitempty"`
	Iterations *int `json:"iterations,omitempty"`
}

// ExperimentConfig represents the structure of the experiment.json configuration file.
type ExperimentConfig struct {
	Name    string   `json:"name"`
	Hash    string   `json:"hash"`
	Fuzzers []string `json:"fuzzers"`
	Timeout *int     `json:"timeout,omitempty"`
	// BenchmarkDuration is the maximum total time in seconds for microbenchmarking.
	BenchmarkDuration *int `json:"benchmark_duration,omitempty"`
	// BurninDuration is the maximum total time in seconds for burn-in.
	BurninDuration *int `json:"burnin_duration,omitempty"`
	// BurninEnabled enables or disables the burn-in phase.
	BurninEnabled *bool `json:"burnin_enabled,omitempty"`
	// <foo>BenchmarkCorpus is the corpus used for <foo> fuzzer microbenchmarking.
	WgslBenchmarkCorpus string        `json:"wgsl_benchmark_corpus"`
	IrBenchmarkCorpus   string        `json:"ir_benchmark_corpus"`
	WgslCorpora         []CorpusDef   `json:"wgsl_corpora"`
	IrCorpora           []CorpusDef   `json:"ir_corpora"`
	DefaultIterations   int           `json:"default_iterations"`
	Durations           []DurationDef `json:"durations"`
}

// IterState tracks the execution status and results of a single fuzzer iteration.
type IterState struct {
	Status        string  `json:"status"` // "pending", "running", "completed"
	StartTime     string  `json:"start_time"`
	EndTime       string  `json:"end_time"`
	PerfScore     float64 `json:"perf_score"`
	LimitType     string  `json:"limit_type"` // "seconds" or "runs"
	LimitValue    int     `json:"limit_value"`
	ActualRuns    int     `json:"actual_runs"`
	ActualSeconds float64 `json:"actual_seconds"`
}

// ExperimentTask represents a single unit of work to be executed by a worker.
type ExperimentTask struct {
	FuzzerName string
	CorpusName string
	CorpusPath string
	LimitType  string // "seconds" or "runs"
	LimitValue int
	Iteration  int
	TaskDir    string
}

// FuzzerConfig contains the details of how a fuzzer should be built/run by the experimental framework
type FuzzerConfig struct {
	mode            FuzzMode
	additionGnFlags map[string]string
}

type GnFlags map[string]string

var (
	baseRequiredGnFlags = GnFlags{
		"use_libfuzzer":          "true",
		"tint_build_wgsl_reader": "true",
		"use_clang_coverage":     "true",
		"optimize_for_fuzzing":   "false",
	}

	fuzzerConfigs = map[string]FuzzerConfig{
		"tint_wgsl_fuzzer": {
			mode:            FuzzModeWgsl,
			additionGnFlags: GnFlags{},
		},
		"tint_ir_fuzzer": {
			mode: FuzzModeIr,
			additionGnFlags: GnFlags{
				"tint_build_ir_binary": "true",
				"tint_has_protobuf":    "true",
			},
		},
		"tint_wgsl_mesa_fuzzer": {
			mode: FuzzModeWgsl,
			additionGnFlags: GnFlags{
				"tint_build_mesa":                  "true",
				"tint_build_fuzzer_vulkan_support": "true",
			},
		},
		"tint_ir_mesa_fuzzer": {
			mode: FuzzModeIr,
			additionGnFlags: GnFlags{
				"tint_build_ir_binary":             "true",
				"tint_has_protobuf":                "true",
				"tint_build_mesa":                  "true",
				"tint_build_fuzzer_vulkan_support": "true",
			},
		},
	}
)

// runExperiment is the entry point for the 'experiment' subcommand.
// It validates the environment, builds binaries if needed, and runs the task queue.
func runExperiment(t *taskConfig) error {
	config, err := loadExperimentConfig(t, t.experimentPath)
	if err != nil {
		return err
	}

	binDir, err := buildExperimentBinariesIfNeeded(t, config)
	if err != nil {
		return err
	}

	machineResultsDir, err := generateResultsDirIfNeeded(t)
	if err != nil {
		return err
	}

	perfScores, needsBurnin, err := runMicrobenchmarkIfNeeded(t, machineResultsDir, config)
	if err != nil {
		return err
	}

	tasks, err := calculateTasks(t, config, machineResultsDir)
	if err != nil {
		return err
	}

	pendingTasks := queueRemainingTasks(t, tasks)

	if err = runPendingTasks(t, pendingTasks, config, perfScores, binDir, needsBurnin); err != nil {
		return err
	}

	fmt.Println("Experiment completed successfully!")
	return nil
}

// loadExperimentConfig reads and parses the experiment.json file from the
// specified experiment root directory, performing both semantic validation
// and mechanical existence checks.
func loadExperimentConfig(t *taskConfig, experimentRoot string) (ExperimentConfig, error) {
	if experimentRoot == "" {
		return ExperimentConfig{}, fmt.Errorf("experiment root path is required")
	}
	configPath := filepath.Join(experimentRoot, "experiment.json")
	if !fileutils.IsFile(configPath, t.osWrapper) {
		return ExperimentConfig{}, fmt.Errorf("experiment configuration file '%s' not found", configPath)
	}

	// Read and parse configuration
	configBytes, err := t.osWrapper.ReadFile(configPath)
	if err != nil {
		return ExperimentConfig{}, fmt.Errorf("failed to read experiment config: %w", err)
	}

	var config ExperimentConfig
	if err := json.Unmarshal(configBytes, &config); err != nil {
		return ExperimentConfig{}, fmt.Errorf("failed to parse experiment config JSON: %w", err)
	}

	// Semantic and Syntactic Validation
	if len(config.Fuzzers) < 1 {
		return ExperimentConfig{}, fmt.Errorf("no fuzzers specified in 'fuzzers' list inside experiment.json")
	}

	activeModes := make(map[FuzzMode]bool)
	for _, fuzzer := range config.Fuzzers {
		cfg, ok := fuzzerConfigs[fuzzer]
		if !ok {
			return ExperimentConfig{}, fmt.Errorf("unsupported fuzzer '%s'. Supported fuzzers are: %s", fuzzer, strings.Join(slices.Collect(maps.Keys(fuzzerConfigs)), ","))
		}
		activeModes[cfg.mode] = true
	}

	for mode := range activeModes {
		benchmarkCorpus := ""
		var corpora []CorpusDef

		switch mode {
		case FuzzModeWgsl:
			benchmarkCorpus = config.WgslBenchmarkCorpus
			corpora = config.WgslCorpora
		case FuzzModeIr:
			benchmarkCorpus = config.IrBenchmarkCorpus
			corpora = config.IrCorpora
		}

		if benchmarkCorpus == "" {
			return ExperimentConfig{}, fmt.Errorf("%s_benchmark_corpus is required in experiment.json because %s fuzzers are specified", mode, strings.ToUpper(mode.String()))
		}

		if len(corpora) < 1 {
			return ExperimentConfig{}, fmt.Errorf("at least one %s_corpora definition is required in experiment.json because %s fuzzers are specified", mode, strings.ToUpper(mode.String()))
		}
	}

	for i, dDef := range config.Durations {
		if dDef.Seconds != nil && dDef.Runs != nil {
			return ExperimentConfig{}, fmt.Errorf("duration at index %d has both 'seconds' and 'runs' defined, which is not allowed", i)
		}
		if dDef.Seconds == nil && dDef.Runs == nil {
			return ExperimentConfig{}, fmt.Errorf("duration at index %d must define either 'seconds' or 'runs'", i)
		}
	}

	// Existence Checks
	corporaDir := filepath.Join(experimentRoot, "corpora")
	for mode := range activeModes {
		benchmarkCorpus := ""
		var corpora []CorpusDef

		switch mode {
		case FuzzModeWgsl:
			benchmarkCorpus = config.WgslBenchmarkCorpus
			corpora = config.WgslCorpora
		case FuzzModeIr:
			benchmarkCorpus = config.IrBenchmarkCorpus
			corpora = config.IrCorpora
		}

		bcPath := filepath.Join(corporaDir, benchmarkCorpus)
		if !fileutils.IsDir(bcPath, t.osWrapper) {
			return ExperimentConfig{}, fmt.Errorf("%s benchmark corpus directory '%s' not found under corpora root '%s'", mode, benchmarkCorpus, corporaDir)
		}

		for _, cDef := range corpora {
			cPath := filepath.Join(corporaDir, cDef.Path)
			if !fileutils.IsDir(cPath, t.osWrapper) {
				return ExperimentConfig{}, fmt.Errorf("%s corpus directory '%s' not found under corpora root '%s'", mode, cDef.Path, corporaDir)
			}
		}
	}

	return config, nil
}

// buildExperimentBinariesIfNeeded ensures that all required fuzzer binaries
// exist in the experiment's bin directory. If any are missing, it builds them.
// When building is confirms that the GN args are correct for building the
// fuzzer, and also warns the user if they have sanitizers enabled, since
// that can significantly skew results.
// Returns the binary directory as a string and nil if all binaries are present
// otherwise returns an error.
func buildExperimentBinariesIfNeeded(t *taskConfig, config ExperimentConfig) (string, error) {
	binDir := filepath.Join(t.experimentPath, "bin")
	missingBinaries := make([]string, 0, len(config.Fuzzers))
	for _, fuzzer := range config.Fuzzers {
		fPath := filepath.Join(binDir, fuzzer+fileutils.ExeExt)
		if !fileutils.IsExe(fPath, t.osWrapper) {
			missingBinaries = append(missingBinaries, fuzzer)
		}
	}

	if len(missingBinaries) == 0 {
		return binDir, nil
	}

	hasSanitizers, err := checkGnArgs(t, missingBinaries)
	if err != nil {
		return "", err
	}

	if hasSanitizers {
		timeoutOverridden := config.Timeout != nil && *config.Timeout > 0
		warnMsg := "\n================================ WARNING ================================\n" +
			"Your build directory has compiler sanitizers (ASan, UBSan, TSan, or MSan) enabled.\n" +
			"Fuzzing with sanitizers will significantly increase the runtime per test case,\n" +
			"which will tend to dominate the results and possibly lead to false-positive timeouts.\n"
		if !timeoutOverridden {
			warnMsg += "We highly recommend overriding the default 5s fuzzer timeout (by adding a \"timeout\"\n" +
				"field to your experiment.json) if you proceed with sanitizers.\n"
		}
		warnMsg += "=========================================================================\n\n"
		fmt.Print(warnMsg)
		confirm, err := promptConfirm("Are you sure you want to proceed with sanitizers enabled?")
		if err != nil {
			return "", fmt.Errorf("failed to read sanitizer confirmation: %w", err)
		}
		if !confirm {
			return "", fmt.Errorf("experiment execution aborted by user due to active sanitizers")
		}
	}

	fmt.Printf("It looks like we are running a new experiment and need to build the fuzzers.\n")
	fmt.Printf("Building will checkout commit '%s' and run gclient sync.\n", config.Hash)
	confirm, err := promptConfirm("Do you want to proceed with the build?")
	if err != nil {
		return "", fmt.Errorf("failed to read build confirmation: %w", err)
	}
	if !confirm {
		return "", fmt.Errorf("experiment execution aborted by user")
	}

	if err := prepareBinaries(t, &config, binDir, missingBinaries); err != nil {
		return "", err
	}

	return binDir, nil
}

// runMicrobenchmarkIfNeeded ensures that performance normalization scores (runs/sec)
// exist for all fuzzers in the experiment. It loads existing scores from
// perf_scores.json if they exist, and runs the microbenchmark for any missing fuzzers,
// saving the results back to the file.
// Returns the scores in a map, whether burnin is still needed, otherwise an error.
func runMicrobenchmarkIfNeeded(t *taskConfig, machineResultsDir string, config ExperimentConfig) (map[string]float64, bool, error) {
	perfScoresPath := filepath.Join(machineResultsDir, "perf_scores.json")
	perfScores := make(map[string]float64)
	if fileutils.IsFile(perfScoresPath, t.osWrapper) {
		perfScoresBytes, err := t.osWrapper.ReadFile(perfScoresPath)
		if err == nil {
			_ = json.Unmarshal(perfScoresBytes, &perfScores)
		}
	}

	burninEnabled := true
	if config.BurninEnabled != nil {
		burninEnabled = *config.BurninEnabled
	}
	needsBurnin := burninEnabled

	for _, fuzzer := range config.Fuzzers {
		if _, ok := perfScores[fuzzer]; !ok {
			if needsBurnin {
				if err := runBurnIn(t, &config); err != nil {
					return nil, false, err
				}
				needsBurnin = false
			}
			fmt.Printf("Running microbenchmark for %s...\n", fuzzer)
			score, err := runMicrobenchmark(t, t.experimentPath, fuzzer, &config)
			if err != nil {
				return nil, false, err
			}
			perfScores[fuzzer] = score
			// Save immediately
			scoresBytes, _ := json.MarshalIndent(perfScores, "", "  ")
			_ = t.osWrapper.WriteFile(perfScoresPath, scoresBytes, 0644)
		}
	}
	return perfScores, needsBurnin, nil
}

// generateResultsDirIfNeeded ensures that the results directory for the current
// machine exists within the experiment path. It creates the directory structure
// 'results/<machine_name>' (defaulting to 'default' if no machine name is set).
// Returns the path to the machine-specific result directory if successful,
// otherwise an error.
func generateResultsDirIfNeeded(t *taskConfig) (string, error) {
	machine := t.machineName
	if machine == "" {
		machine = "default"
	}
	machineResultsDir := filepath.Join(t.experimentPath, "results", machine)
	if err := t.osWrapper.MkdirAll(machineResultsDir, 0755); err != nil {
		return "", fmt.Errorf("failed to create machine results directory '%s': %w", machineResultsDir, err)
	}
	return machineResultsDir, nil
}

// calculateTasks creates the full list of ExperimentTasks based on the
// experiment configuration. It iterates through all fuzzers and their
// corresponding corpora, producing tasks for each combination and
// duration.
// Returns a slice of ExperimentTask if successful, otherwise an error.
func calculateTasks(t *taskConfig, config ExperimentConfig, machineResultsDir string) ([]ExperimentTask, error) {
	corporaDir := filepath.Join(t.experimentPath, "corpora")
	var tasks []ExperimentTask
	for _, fuzzer := range config.Fuzzers {
		var corpora []CorpusDef
		cfg, _ := fuzzerConfigs[fuzzer]
		switch cfg.mode {
		case FuzzModeWgsl:
			corpora = config.WgslCorpora
		case FuzzModeIr:
			corpora = config.IrCorpora
		default:
			return nil, fmt.Errorf("unknown fuzz mode %d", cfg.mode)
		}

		for _, corpus := range corpora {
			fuzzerTasks, err := calculateTasksForFuzzer(fuzzer, corpus, corporaDir, machineResultsDir, &config)
			if err != nil {
				return nil, err
			}
			tasks = append(tasks, fuzzerTasks...)
		}
	}

	fmt.Printf("Produced %d total tasks based on the experiment plan!\n", len(tasks))
	return tasks, nil
}

// queueRemainingTasks filters the list of tasks to identify those that are
// pending or were interrupted, based on the presence and content of a
// state.json file in the task directory. It also ensures the task's corpus
// directory is prepared.
// Returns a slice of ExperimentTask containing only the remaining tasks to be run.
func queueRemainingTasks(t *taskConfig, tasks []ExperimentTask) []ExperimentTask {
	// Queue up pending/interrupted tasks
	var pendingTasks []ExperimentTask
	for _, task := range tasks {
		statePath := filepath.Join(task.TaskDir, "state.json")
		if fileutils.IsFile(statePath, t.osWrapper) {
			stateBytes, err := t.osWrapper.ReadFile(statePath)
			if err == nil {
				var state IterState
				if err := json.Unmarshal(stateBytes, &state); err == nil && state.Status == "completed" {
					continue // already completed, skip
				}
			}
		}
		// Reset/Prepare task folder
		_ = t.osWrapper.MkdirAll(filepath.Join(task.TaskDir, "corpus"), 0755)
		pendingTasks = append(pendingTasks, task)
	}

	fmt.Printf("Found %d pending/incomplete tasks!\n", len(pendingTasks))
	return pendingTasks
}

// runPendingTasks executes the provided list of experiment tasks using a parallel worker pool.
// It manages worker synchronization and context cancellation. It returns the first error
// encountered
func runPendingTasks(t *taskConfig, pendingTasks []ExperimentTask, config ExperimentConfig, perfScores map[string]float64, binDir string, needsBurnin bool) error {
	if len(pendingTasks) == 0 {
		return nil
	}

	if needsBurnin {
		if err := runBurnIn(t, &config); err != nil {
			return err
		}
	}

	fmt.Printf("Executing pending/incomplete tasks using %d parallel jobs...\n", t.numProcesses)

	taskChan := make(chan ExperimentTask, len(pendingTasks))
	for _, task := range pendingTasks {
		taskChan <- task
	}
	close(taskChan)

	var wg sync.WaitGroup
	errChan := make(chan error, t.numProcesses)
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()

	timeoutVal := 5
	if config.Timeout != nil && *config.Timeout > 0 {
		timeoutVal = *config.Timeout
	}

	for i := 0; i < t.numProcesses; i++ {
		wg.Add(1)
		go func() {
			defer wg.Done()
			for {
				select {
				case <-ctx.Done():
					return
				case task, ok := <-taskChan:
					if !ok {
						return
					}
					score := perfScores[task.FuzzerName]
					if err := executeTask(ctx, t, binDir, task, score, timeoutVal); err != nil {
						if !errors.Is(err, context.Canceled) && !errors.Is(err, context.DeadlineExceeded) {
							errChan <- err
							cancel()
						}
						return
					}
				}
			}
		}()
	}

	wg.Wait()
	close(errChan)

	if len(errChan) > 0 {
		return <-errChan // return first error encountered
	}

	fmt.Printf("Completed executing tasks!\n")
	return nil
}

// GnValue holds the string value of a GN argument.
type GnValue struct {
	Value string `json:"value"`
}

// GnArg represents a single GN argument as returned by 'gn args --json'.
type GnArg struct {
	Name    string   `json:"name"`
	Current *GnValue `json:"current,omitempty"`
	Default *GnValue `json:"default,omitempty"`
}

// GetValue returns the effective value of a GN argument, stripping quotes.
func (g *GnArg) GetValue() string {
	val := ""
	if g.Current != nil {
		val = g.Current.Value
	} else if g.Default != nil {
		val = g.Default.Value
	}
	if strings.HasPrefix(val, "\"") && strings.HasSuffix(val, "\"") {
		val = strings.Trim(val, "\"")
	}
	return val
}

// promptConfirm displays a yes/no prompt to the user.
func promptConfirm(msg string) (bool, error) {
	fmt.Printf("%s [y/N]: ", msg)
	reader := bufio.NewReader(os.Stdin)
	text, err := reader.ReadString('\n')
	if err != nil {
		return false, err
	}
	text = strings.TrimSpace(strings.ToLower(text))
	return text == "y" || text == "yes", nil
}

// checkGnArgs verifies that the build directory has the required GN flags set for the fuzzers being tested.
// It also checks and returns true if any standard compiler sanitizers are enabled.
func checkGnArgs(t *taskConfig, fuzzers []string) (bool, error) {
	// Get current GN args for build and put in lookup table
	out, err := t.runCmd("gn", "args", t.build, "--list", "--json")
	if err != nil {
		return false, fmt.Errorf("failed to query GN arguments for build directory '%s': %w", t.build, err)
	}

	var args []GnArg
	if err := json.Unmarshal(out, &args); err != nil {
		return false, fmt.Errorf("failed to parse GN arguments JSON: %w", err)
	}

	flagValues := make(map[string]string)
	for _, arg := range args {
		flagValues[arg.Name] = arg.GetValue()
	}

	// Determine what flag values need to be set for the fuzzers being run
	requiredFlags := maps.Clone(baseRequiredGnFlags)
	for _, fuzzer := range fuzzers {
		cfg, _ := fuzzerConfigs[fuzzer]
		maps.Copy(requiredFlags, cfg.additionGnFlags)
	}

	// Check required flag state against lookup table
	var incorrect []string
	for flag, req := range requiredFlags {
		val := flagValues[flag]
		if val != req {
			incorrect = append(incorrect, fmt.Sprintf("%s (expected: %s, actual: %s)", flag, req, val))
		}
	}

	if len(incorrect) > 0 {
		return false, fmt.Errorf("the build directory '%s' has incorrect/missing GN configuration flags:\n  - %s\nPlease update your GN args and re-run", t.build, strings.Join(incorrect, "\n  - "))
	}

	hasSanitizers := flagValues["is_asan"] == "true" ||
		flagValues["is_ubsan"] == "true" ||
		flagValues["is_tsan"] == "true" ||
		flagValues["is_msan"] == "true"

	return hasSanitizers, nil
}

// prepareBinaries checks out the specified git hash, syncs dependencies,
// builds the fuzzers, and copies them to the experiment's bin directory.
func prepareBinaries(t *taskConfig, config *ExperimentConfig, binDir string, fuzzers []string) error {
	return t.atGitHash(config.Hash,
		func() error {
			if err := t.syncAndBuildTargets(fuzzers); err != nil {
				return err
			}

			// Create bin folder and copy compiled executables
			if err := t.osWrapper.MkdirAll(binDir, 0755); err != nil {
				return fmt.Errorf("failed to create binary folder '%s': %w", binDir, err)
			}

			for _, fuzzer := range fuzzers {
				srcPath := filepath.Join(t.build, fuzzer+fileutils.ExeExt)
				dstPath := filepath.Join(binDir, fuzzer+fileutils.ExeExt)
				if err := fileutils.CopyFile(dstPath, srcPath, t.osWrapper); err != nil {
					return fmt.Errorf("failed to copy built binary %s to bin folder: %w", fuzzer, err)
				}
			}

			// Copy any companion shared libraries (*.so, *.dylib, *.dll) from build directory
			files, err := t.osWrapper.ReadDir(t.build)
			if err == nil {
				for _, f := range files {
					if !f.IsDir() {
						ext := filepath.Ext(f.Name())
						if ext == ".so" || ext == ".dylib" || ext == ".dll" {
							srcLib := filepath.Join(t.build, f.Name())
							dstLib := filepath.Join(binDir, f.Name())
							_ = fileutils.CopyFile(dstLib, srcLib, t.osWrapper)
						}
					}
				}
			}
			return nil
		})
}

// runMicrobenchmark executes a short fuzzer run to determine the execution
// speed (runs/sec) on the current hardware for normalization of results.
func runMicrobenchmark(t *taskConfig, root string, fuzzer string, config *ExperimentConfig) (float64, error) {
	// Find the first relevant corpus in the configuration
	var corpusPath string
	cfg, _ := fuzzerConfigs[fuzzer]
	switch cfg.mode {
	case FuzzModeWgsl:
		corpusPath = filepath.Join(root, "corpora", config.WgslBenchmarkCorpus)
	case FuzzModeIr:
		corpusPath = filepath.Join(root, "corpora", config.IrBenchmarkCorpus)
	default:
		return 1.0, fmt.Errorf("unknown fuzz mode %d", cfg.mode)
	}

	binPath := filepath.Join(root, "bin", fuzzer+fileutils.ExeExt)

	timeoutVal := 5
	if config.Timeout != nil && *config.Timeout > 0 {
		timeoutVal = *config.Timeout
	}

	benchmarkDuration := 60
	if config.BenchmarkDuration != nil && *config.BenchmarkDuration > 0 {
		benchmarkDuration = *config.BenchmarkDuration
	}

	actualRuns, elapsed, err := runBenchmarkCmd(t, binPath, corpusPath, benchmarkDuration, timeoutVal)
	if err != nil {
		return 1.0, err
	}

	score := float64(actualRuns) / elapsed
	if score <= 0 {
		score = 1.0
	}
	fmt.Printf("Microbenchmark result for %s: %d runs in %.2fs (%.2f runs/sec)\n", fuzzer, actualRuns, elapsed, score)
	return score, nil
}

// runBenchmarkCmd runs a single fuzzer benchmark execution for the given duration (in seconds).
// It returns the number of runs executed, the actual elapsed time, and any error.
func runBenchmarkCmd(t *taskConfig, binPath string, corpusPath string, duration int, timeoutVal int) (int, float64, error) {
	tmpOut, err := t.osWrapper.MkdirTemp("", "perf_out")
	if err != nil {
		return 0, 0, err
	}
	defer t.osWrapper.RemoveAll(tmpOut)

	args := []string{tmpOut, corpusPath, fmt.Sprintf("-timeout=%d", timeoutVal), fmt.Sprintf("-max_total_time=%d", duration)}

	start := time.Now()
	out, err := t.runCmd(binPath, args...)
	elapsed := time.Since(start).Seconds()

	if err != nil {
		// The fuzzer may exit with non-zero if interrupted by max_total_time or if it hit a crash report, which is
		// fine, unless it exited really fast, since that means it is finding issues quickly, which means that the whole
		// experimental apparatus is not going to work well
		if elapsed < 1.0 {
			return 0, elapsed, fmt.Errorf("microbenchmark terminated too quickly: %w", err)
		}
	}

	// Parse actual runs performed from out
	actualRuns, err := parseActualRuns(out)
	if err != nil {
		return 0, elapsed, err
	}

	return actualRuns, elapsed, nil
}

// runBurnIn runs the burn-in phase.
// It executes microbenchmarks for each of the configured fuzzers in parallel matching t.numProcesses.
func runBurnIn(t *taskConfig, config *ExperimentConfig) error {
	burninDuration := 300
	if config.BurninDuration != nil {
		burninDuration = *config.BurninDuration
	}

	fmt.Printf("Starting burn-in phase for %ds using %d parallel jobs...\n", burninDuration, t.numProcesses)

	timeoutVal := 5
	if config.Timeout != nil && *config.Timeout > 0 {
		timeoutVal = *config.Timeout
	}

	var wg sync.WaitGroup
	errChan := make(chan error, t.numProcesses)

	for i := 0; i < t.numProcesses; i++ {
		fuzzer := config.Fuzzers[i%len(config.Fuzzers)]
		var corpusPath string
		cfg, _ := fuzzerConfigs[fuzzer]
		switch cfg.mode {
		case FuzzModeWgsl:
			corpusPath = filepath.Join(t.experimentPath, "corpora", config.WgslBenchmarkCorpus)
		case FuzzModeIr:
			corpusPath = filepath.Join(t.experimentPath, "corpora", config.IrBenchmarkCorpus)
		default:
			return fmt.Errorf("unknown fuzz mode %d for fuzzer %s", cfg.mode, fuzzer)
		}

		binPath := filepath.Join(t.experimentPath, "bin", fuzzer+fileutils.ExeExt)

		wg.Add(1)
		go func(workerID int, f string, cp string, bp string) {
			defer wg.Done()
			_, _, err := runBenchmarkCmd(t, bp, cp, burninDuration, timeoutVal)
			if err != nil {
				errChan <- fmt.Errorf("burn-in worker %d failed: %w", workerID, err)
			}
		}(i, fuzzer, corpusPath, binPath)
	}

	wg.Wait()
	close(errChan)

	if len(errChan) > 0 {
		return <-errChan
	}

	fmt.Println("Burn-in phase completed successfully!")
	return nil
}

// calculateTasksForFuzzer creates the list of ExperimentTasks for a specific
// fuzzer and corpus combination based on the experiment durations.
func calculateTasksForFuzzer(fuzzer string, corpus CorpusDef, corporaDir string, machineDir string, config *ExperimentConfig) ([]ExperimentTask, error) {
	var tasks []ExperimentTask
	cPath := filepath.Join(corporaDir, corpus.Path)

	for _, dDef := range config.Durations {
		limitType := "seconds"
		limitValue := 0
		if dDef.Seconds != nil {
			limitType = "seconds"
			limitValue = *dDef.Seconds
		} else {
			limitType = "runs"
			limitValue = *dDef.Runs
		}

		iterations := config.DefaultIterations
		if dDef.Iterations != nil {
			iterations = *dDef.Iterations
		}

		limitStr := fmt.Sprintf("%s_%d", limitType, limitValue)

		for i := 1; i <= iterations; i++ {
			taskDir := filepath.Join(machineDir, fuzzer, corpus.Name, limitStr, fmt.Sprintf("iter_%d", i))
			tasks = append(tasks, ExperimentTask{
				FuzzerName: fuzzer,
				CorpusName: corpus.Name,
				CorpusPath: cPath,
				LimitType:  limitType,
				LimitValue: limitValue,
				Iteration:  i,
				TaskDir:    taskDir,
			})
		}
	}
	return tasks, nil
}

// executeTask runs a single fuzzer iteration, manages its state file,
// and captures the output logs and performance data.
func executeTask(ctx context.Context, t *taskConfig, binDir string, task ExperimentTask, score float64, timeoutVal int) error {
	statePath := filepath.Join(task.TaskDir, "state.json")

	// Update state to running
	state := IterState{
		Status:     "running",
		StartTime:  time.Now().Format(time.RFC3339),
		PerfScore:  score,
		LimitType:  task.LimitType,
		LimitValue: task.LimitValue,
	}
	stateBytes, _ := json.MarshalIndent(state, "", "  ")
	_ = t.osWrapper.WriteFile(statePath, stateBytes, 0644)

	corpusOut := filepath.Join(task.TaskDir, "corpus")
	_ = t.osWrapper.MkdirAll(corpusOut, 0755)

	absCorpusOut, err := filepath.Abs(corpusOut)
	if err != nil {
		return fmt.Errorf("failed to get absolute path for corpus out: %w", err)
	}

	absCorpusPath, err := filepath.Abs(task.CorpusPath)
	if err != nil {
		return fmt.Errorf("failed to get absolute path for corpus input: %w", err)
	}

	args := []string{absCorpusOut, absCorpusPath, fmt.Sprintf("-timeout=%d", timeoutVal)}
	if task.LimitType == "seconds" {
		args = append(args, fmt.Sprintf("-max_total_time=%d", task.LimitValue))
	} else {
		args = append(args, fmt.Sprintf("-runs=%d", task.LimitValue))
	}

	cfg, _ := fuzzerConfigs[task.FuzzerName]
	// Add dictionary if running WGSL fuzzer
	if cfg.mode == FuzzModeWgsl {
		dictPath := filepath.Join(filepath.Join(fileutils.DawnRoot(t.osWrapper), "src", "tint", "cmd", "fuzz", "wgsl"), "dictionary.txt")
		if fileutils.IsFile(dictPath, t.osWrapper) {
			absDictPath, err := filepath.Abs(dictPath)
			if err != nil {
				return fmt.Errorf("failed to get absolute path for dictionary: %w", err)
			}
			args = append(args, "-dict="+absDictPath)
		}
	}

	fmt.Printf("[%s] Starting: %s on %s (%s=%d, iter %d)\n",
		time.Now().Format("15:04:05"), task.FuzzerName, task.CorpusName, task.LimitType, task.LimitValue, task.Iteration)

	start := time.Now()
	// Run the binary directly from binDir, setting working directory to TaskDir so raw profraw files are dumped right there!
	binPath := filepath.Join(binDir, task.FuzzerName+fileutils.ExeExt)
	absTaskBin, err := filepath.Abs(binPath)
	if err != nil {
		return fmt.Errorf("failed to get absolute path of fuzzer binary: %w", err)
	}

	var out []byte
	for retry := 0; retry < 5; retry++ {
		cmd := t.execWrapper.CommandContext(ctx, absTaskBin, args...).WithDir(task.TaskDir)
		out, err = cmd.RunWithCombinedOutput()
		if err == nil {
			break
		}
		if strings.Contains(err.Error(), "text file busy") {
			time.Sleep(100 * time.Millisecond)
			continue
		}
		break
	}
	duration := time.Since(start)

	if err != nil {
		if ctx.Err() != nil {
			return ctx.Err()
		}
		if t.verbose {
			fmt.Printf("Fuzzer process returned error/exit status: %v\n", err)
		}
	}

	// Write logs
	logPath := filepath.Join(task.TaskDir, "fuzzer.log")
	_ = t.osWrapper.WriteFile(logPath, out, 0644)

	// Parse actual runs completed
	actualRuns, err := parseActualRuns(out)
	if err != nil {
		return err
	}

	state.Status = "completed"
	state.EndTime = time.Now().Format(time.RFC3339)
	state.ActualRuns = actualRuns
	state.ActualSeconds = duration.Seconds()

	fmt.Printf("[%s] Completed: %s on %s (iter %d) in %.2fs, %d runs\n",
		time.Now().Format("15:04:05"), task.FuzzerName, task.CorpusName, task.Iteration, duration.Seconds(), actualRuns)

	stateBytes, _ = json.MarshalIndent(state, "", "  ")
	_ = t.osWrapper.WriteFile(statePath, stateBytes, 0644)

	return nil
}

// parseActualRuns extracts the number of fuzzer executions from the fuzzer output.
func parseActualRuns(output []byte) (int, error) {
	// First, try to parse the 'stat::number_of_executed_units' line.
	re := regexp.MustCompile(`stat::number_of_executed_units:\s*(\d+)`)
	if match := re.FindStringSubmatch(string(output)); len(match) > 1 {
		if val, err := strconv.Atoi(match[1]); err == nil {
			return val, nil
		}
	}

	// Fallback to parsing pulse lines like: #1234	PULSE
	rePulse := regexp.MustCompile(`#(\d+)\s+`)
	matches := rePulse.FindAllStringSubmatch(string(output), -1)
	if len(matches) > 0 {
		lastMatch := matches[len(matches)-1]
		if val, err := strconv.Atoi(lastMatch[1]); err == nil {
			return val, nil
		}
	}

	return 0, fmt.Errorf("failed to parse actual runs from fuzzer output")
}
