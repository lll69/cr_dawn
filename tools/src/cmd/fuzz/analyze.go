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
	"encoding/json"
	"fmt"
	"math"
	"os"
	"path/filepath"
	"sort"
	"strconv"
	"strings"
	"unicode/utf8"

	"dawn.googlesource.com/dawn/tools/src/fileutils"
)

// CoverageStats holds the line coverage metrics for a specific code segment.
type CoverageStats struct {
	LinesFound int     `json:"lines_found"`
	LinesHit   int     `json:"lines_hit"`
	Percentage float64 `json:"percentage"`
}

// IterCoverage aggregates coverage statistics across different project components.
type IterCoverage struct {
	TintCore CoverageStats `json:"tint_core"`
	Mesa     CoverageStats `json:"mesa"`
	DirectX  CoverageStats `json:"directx"`
}

// AggregatedResult stores the combined metrics for multiple iterations of a specific
// fuzzer, corpus, and limit configuration.
type AggregatedResult struct {
	FuzzerName      string
	CorpusName      string
	LimitType       string
	LimitValue      int
	Segment         string
	ActualRuns      []float64
	ActualSeconds   []float64
	NormalizedSecs  []float64
	CoveragePercent []float64
	CoveragePerSec  []float64
}

type AnalyzeTask struct {
	Machine    string
	Fuzzer     string
	Corpus     string
	LimitType  string
	LimitValue int
	Iter       int
	IterDir    string
	State      IterState
	Coverage   IterCoverage
}

type TrajectoryPoint struct {
	LimitType    string
	LimitValue   int
	NormSecsAvg  float64
	NormSecsSem  float64
	CovAvg       float64
	CovSem       float64
	CovRate      float64
	CovRateError float64
	N            int
}

// runAnalyze generates a Markdown performance and coverage report by analyzing
// the results of completed fuzzing iterations stored in the report path.
func runAnalyze(t *taskConfig) error {
	settings, err := loadExperimentSettings(t, t.analyzePath)
	if err != nil {
		return err
	}

	resultsDir := filepath.Join(t.analyzePath, "results")
	if !fileutils.IsDir(resultsDir, t.osWrapper) {
		return fmt.Errorf("results directory '%s' not found", resultsDir)
	}

	machines, err := findMachines(t, resultsDir)
	if err != nil {
		return err
	}

	// Build tasks list from configuration
	reportTasks, err := calculateReportTasks(t, machines, resultsDir, settings)
	if err != nil {
		return err
	}

	if len(reportTasks) == 0 {
		return fmt.Errorf("no completed iterations found to analyze")
	}

	fmt.Printf("Successfully loaded coverage data for %d task iterations.\n", len(reportTasks))

	aggregations := gatherAndAggregateResults(reportTasks)

	// Generate Output
	var reportBuilder strings.Builder
	reportBuilder.WriteString(fmt.Sprintf("# Experiment Performance and Coverage Report: %s\n\n", settings.Name))
	reportBuilder.WriteString(fmt.Sprintf("- **Git Hash**: `%s`\n", settings.Hash))
	if t.machineName != "" {
		reportBuilder.WriteString(fmt.Sprintf("- **Target Machine**: `%s`\n", t.machineName))
	} else {
		reportBuilder.WriteString("- **Machines Merged**:\n")
		for _, m := range machines {
			reportBuilder.WriteString(fmt.Sprintf("  - `%s`\n", m))
		}
	}

	// Sort keys for deterministic output
	var keys []string
	for k := range aggregations {
		keys = append(keys, k)
	}
	sort.Slice(keys, func(i, j int) bool {
		partsI := strings.Split(keys[i], "|")
		partsJ := strings.Split(keys[j], "|")
		// Sort by Fuzzer, Corpus, Segment, LimitType, LimitValue
		for idx := 0; idx < len(partsI); idx++ {
			if partsI[idx] != partsJ[idx] {
				if idx == 3 { // limit value conversion
					valI, _ := strconv.Atoi(partsI[idx])
					valJ, _ := strconv.Atoi(partsJ[idx])
					return valI < valJ
				}
				return partsI[idx] < partsJ[idx]
			}
		}
		return false
	})

	reportBuilder.WriteString("\n## Detailed Coverage Trajectories\n\n")

	trajectories := make(map[string][]TrajectoryPoint)
	for _, k := range keys {
		agg := aggregations[k]
		covAvg, covSd := stats(agg.CoveragePercent)
		normSecsAvg, normSecsSd := stats(agg.NormalizedSecs)
		N := len(agg.CoveragePercent)

		covSem := 0.0
		if N > 0 {
			covSem = covSd / math.Sqrt(float64(N))
		}

		normSecsSem := 0.0
		if N > 0 {
			normSecsSem = normSecsSd / math.Sqrt(float64(N))
		}

		covRate := 0.0
		if normSecsAvg > 0 {
			covRate = covAvg / normSecsAvg
		}

		// Quadrature error propagation: SE_R = R * sqrt((SE_C / C)^2 + (SE_T / T)^2)
		covRateError := 0.0
		if covRate > 0 && covAvg > 0 && normSecsAvg > 0 {
			relCovErr := covSem / covAvg
			relTimeErr := normSecsSem / normSecsAvg
			covRateError = covRate * math.Sqrt(relCovErr*relCovErr+relTimeErr*relTimeErr)
		}

		tKey := fmt.Sprintf("%s - %s (%s)", agg.FuzzerName, agg.CorpusName, agg.Segment)
		trajectories[tKey] = append(trajectories[tKey], TrajectoryPoint{
			LimitType:    agg.LimitType,
			LimitValue:   agg.LimitValue,
			NormSecsAvg:  normSecsAvg,
			NormSecsSem:  normSecsSem,
			CovAvg:       covAvg,
			CovSem:       covSem,
			CovRate:      covRate,
			CovRateError: covRateError,
			N:            N,
		})
	}

	// Sort trajectories keys
	var tKeys []string
	for k := range trajectories {
		tKeys = append(tKeys, k)
	}
	sort.Strings(tKeys)

	for _, tk := range tKeys {
		points := trajectories[tk]
		// Sort points by limit type and value
		sort.Slice(points, func(i, j int) bool {
			if points[i].LimitType != points[j].LimitType {
				return points[i].LimitType < points[j].LimitType
			}
			return points[i].LimitValue < points[j].LimitValue
		})

		reportBuilder.WriteString(fmt.Sprintf("### %s\n\n", tk))

		trajectoryHeaders := []string{"Samples (N)", "Target Limit", "Normalized CPU Seconds (Avg ± SEM)", "Coverage % (Avg ± SEM)", "Coverage Rate (%/sec) (Avg ± SEM)"}
		var trajectoryRows [][]string
		for _, pt := range points {
			limitStr := fmt.Sprintf("%d %s", pt.LimitValue, pt.LimitType)
			normSecsStr := fmt.Sprintf("%.2f ± %.2f", pt.NormSecsAvg, pt.NormSecsSem)
			covStr := fmt.Sprintf("%.2f%% ± %.2f%%", pt.CovAvg, pt.CovSem)
			covRateStr := fmt.Sprintf("%.6f ± %.6f", pt.CovRate, pt.CovRateError)
			nStr := fmt.Sprintf("%d", pt.N)

			trajectoryRows = append(trajectoryRows, []string{
				nStr,
				limitStr,
				normSecsStr,
				covStr,
				covRateStr,
			})
		}
		reportBuilder.WriteString(formatMarkdownTable(trajectoryHeaders, trajectoryRows))
		reportBuilder.WriteString("\n")
	}

	// Save Report File
	reportFile := filepath.Join(t.analyzePath, "experiment_report.md")
	if err := t.osWrapper.WriteFile(reportFile, []byte(reportBuilder.String()), 0644); err != nil {
		return fmt.Errorf("failed to write report file: %w", err)
	}

	// Generate Raw Iteration CSV Output
	var csvBuilder strings.Builder
	csvBuilder.WriteString("Machine,Fuzzer,Corpus,LimitType,LimitValue,Iteration,PerfScore,ActualSeconds,ActualRuns,NormalizedCPUSeconds," +
		"TintCore_LinesFound,TintCore_LinesHit,TintCore_CoveragePercent," +
		"Mesa_LinesFound,Mesa_LinesHit,Mesa_CoveragePercent," +
		"DirectX_LinesFound,DirectX_LinesHit,DirectX_CoveragePercent\n")

	for _, ci := range reportTasks {
		normalizedSecs := (ci.State.ActualSeconds * ci.State.PerfScore) / 1000.0

		csvBuilder.WriteString(fmt.Sprintf("%s,%s,%s,%s,%d,%d,%.4f,%.2f,%d,%.4f,%d,%d,%.2f,%d,%d,%.2f,%d,%d,%.2f\n",
			ci.Machine,
			ci.Fuzzer,
			ci.Corpus,
			ci.LimitType,
			ci.LimitValue,
			ci.Iter,
			ci.State.PerfScore,
			ci.State.ActualSeconds,
			ci.State.ActualRuns,
			normalizedSecs,
			ci.Coverage.TintCore.LinesFound,
			ci.Coverage.TintCore.LinesHit,
			ci.Coverage.TintCore.Percentage,
			ci.Coverage.Mesa.LinesFound,
			ci.Coverage.Mesa.LinesHit,
			ci.Coverage.Mesa.Percentage,
			ci.Coverage.DirectX.LinesFound,
			ci.Coverage.DirectX.LinesHit,
			ci.Coverage.DirectX.Percentage,
		))
	}

	csvFile := filepath.Join(t.analyzePath, "raw_iteration_data.csv")
	if err := t.osWrapper.WriteFile(csvFile, []byte(csvBuilder.String()), 0644); err != nil {
		return fmt.Errorf("failed to write raw CSV file: %w", err)
	}

	fmt.Printf("\nReport generated successfully at: %s\n", reportFile)
	fmt.Printf("Raw iteration metrics exported successfully to: %s\n", csvFile)
	fmt.Println("\n--- SUMMARY REPORT ---")
	fmt.Println(reportBuilder.String()[:min(1500, len(reportBuilder.String()))] + "...\n[Report truncated in output]")
	fmt.Println("----------------------")

	return nil
}

func gatherAndAggregateResults(reportTasks []AnalyzeTask) map[string]*AggregatedResult {
	// Group and aggregate
	// Key: Fuzzer + "|" + Corpus + "|" + LimitType + "|" + LimitValue + "|" + Segment
	aggregations := make(map[string]*AggregatedResult)

	for _, ci := range reportTasks {
		segments := []struct {
			Name  string
			Stats CoverageStats
		}{
			{"Tint Core", ci.Coverage.TintCore},
			{"Mesa", ci.Coverage.Mesa},
			{"DirectX", ci.Coverage.DirectX},
		}

		for _, seg := range segments {
			if seg.Stats.LinesFound == 0 {
				continue // skip reporting empty segments (e.g. Mesa if not a Mesa fuzzer)
			}

			key := fmt.Sprintf("%s|%s|%s|%d|%s", ci.Fuzzer, ci.Corpus, ci.LimitType, ci.LimitValue, seg.Name)
			agg, ok := aggregations[key]
			if !ok {
				agg = &AggregatedResult{
					FuzzerName: ci.Fuzzer,
					CorpusName: ci.Corpus,
					LimitType:  ci.LimitType,
					LimitValue: ci.LimitValue,
					Segment:    seg.Name,
				}
				aggregations[key] = agg
			}

			agg.ActualRuns = append(agg.ActualRuns, float64(ci.State.ActualRuns))
			agg.ActualSeconds = append(agg.ActualSeconds, ci.State.ActualSeconds)

			// Normalization: CPU Seconds = (ActualSeconds * PerfScore) / 1000
			normalizedSecs := (ci.State.ActualSeconds * ci.State.PerfScore) / 1000.0
			agg.NormalizedSecs = append(agg.NormalizedSecs, normalizedSecs)
			agg.CoveragePercent = append(agg.CoveragePercent, seg.Stats.Percentage)

			covPerSec := 0.0
			if normalizedSecs > 0 {
				covPerSec = seg.Stats.Percentage / normalizedSecs
			}
			agg.CoveragePerSec = append(agg.CoveragePerSec, covPerSec)
		}
	}
	return aggregations
}

func calculateReportTasks(t *taskConfig, machines []string, resultsDir string, settings ExperimentSettings) ([]AnalyzeTask, error) {
	var reportTasks []AnalyzeTask

	for _, machine := range machines {
		machineDir := filepath.Join(resultsDir, machine)
		perfScoresPath := filepath.Join(machineDir, "perf_scores.json")
		perfScores := make(map[string]float64)
		if fileutils.IsFile(perfScoresPath, t.osWrapper) {
			psBytes, err := t.osWrapper.ReadFile(perfScoresPath)
			if err == nil {
				_ = json.Unmarshal(psBytes, &perfScores)
			}
		}

		for _, fuzzer := range settings.Fuzzers {
			score := perfScores[fuzzer]
			if score <= 0 {
				score = 1.0
			}

			var corpora []CorpusDef
			cfg, _ := fuzzerConfigs[fuzzer]
			switch cfg.mode {
			case FuzzModeWgsl:
				corpora = settings.WgslCorpora
			case FuzzModeIr:
				corpora = settings.IrCorpora
			default:
				return nil, fmt.Errorf("unknown fuzz mode %d", cfg.mode)
			}

			for _, corpus := range corpora {
				tasks, err := calculateReportTasksForFuzzer(t, settings, machineDir, fuzzer, corpus, machine)
				reportTasks = append(reportTasks, tasks...)
				if err != nil {
					return nil, err
				}
			}
		}
	}

	return reportTasks, nil
}

func calculateReportTasksForFuzzer(t *taskConfig, settings ExperimentSettings, machineDir string, fuzzer string, corpus CorpusDef, machine string) ([]AnalyzeTask, error) {
	var tasks []AnalyzeTask
	for _, dDef := range settings.Durations {
		limitType := "seconds"
		limitValue := 0
		if dDef.Seconds != nil {
			limitType = "seconds"
			limitValue = *dDef.Seconds
		} else if dDef.Runs != nil {
			limitType = "runs"
			limitValue = *dDef.Runs
		}

		iterations := settings.DefaultIterations
		if dDef.Iterations != nil {
			iterations = *dDef.Iterations
		}

		limitStr := fmt.Sprintf("%s_%d", limitType, limitValue)

		for i := 1; i <= iterations; i++ {
			iterDir := filepath.Join(machineDir, fuzzer, corpus.Name, limitStr, fmt.Sprintf("iter_%d", i))
			statePath := filepath.Join(iterDir, "state.json")

			stateBytes, err := t.osWrapper.ReadFile(statePath)
			if err != nil {
				return nil, err
			}

			var state IterState
			if err := json.Unmarshal(stateBytes, &state); err != nil || state.Status != "completed" {
				return nil, err
			}

			if state.PerfScore <= 0 {
				return nil, fmt.Errorf("invalid perf score for fuzzer: %s", fuzzer)
			}

			// Run or load coverage
			cov, err := getOrRunCoverage(t, t.analyzePath, machine, fuzzer, corpus, limitStr, i, iterDir)
			if err != nil {
				return nil, fmt.Errorf("Warning: failed to get/run coverage for %s/%s iter %d: %v\n", fuzzer, corpus.Name, i, err)
			}

			tasks = append(tasks, AnalyzeTask{
				Machine:    machine,
				Fuzzer:     fuzzer,
				Corpus:     corpus.Name,
				LimitType:  limitType,
				LimitValue: limitValue,
				Iter:       i,
				IterDir:    iterDir,
				State:      state,
				Coverage:   cov,
			})
		}
	}
	return tasks, nil
}

func findMachines(t *taskConfig, resultsDir string) ([]string, error) {
	// Find machine folders
	var machines []string
	if t.machineName != "" {
		mPath := filepath.Join(resultsDir, t.machineName)
		if !fileutils.IsDir(mPath, t.osWrapper) {
			return nil, fmt.Errorf("specified machine results directory '%s' not found", mPath)
		}
		machines = append(machines, t.machineName)
	} else {
		// Scan results Dir
		files, err := t.osWrapper.ReadDir(resultsDir)
		if err != nil {
			return nil, fmt.Errorf("failed to read results directory: %w", err)
		}
		for _, f := range files {
			if f.IsDir() {
				machines = append(machines, f.Name())
			}
		}
	}

	if len(machines) == 0 {
		return nil, fmt.Errorf("no machine results found under '%s'", resultsDir)
	}

	fmt.Printf("Analyzing results from machines: %s\n", strings.Join(machines, ", "))
	return machines, nil
}

// stats calculates the arithmetic mean and sample standard deviation for a slice of float64.
func stats(vals []float64) (avg float64, sd float64) {
	if len(vals) == 0 {
		return 0, 0
	}
	sum := 0.0
	for _, v := range vals {
		sum += v
	}
	avg = sum / float64(len(vals))

	if len(vals) < 2 {
		return avg, 0
	}

	sqSum := 0.0
	for _, v := range vals {
		diff := v - avg
		sqSum += diff * diff
	}
	variance := sqSum / float64(len(vals)-1)
	sd = math.Sqrt(variance)
	return avg, sd
}

// getOrRunCoverage retrieves cached coverage data for an iteration or executes
// the coverage collection script if the data is missing.
func getOrRunCoverage(t *taskConfig, root string, machine string, fuzzer string, corpus CorpusDef, limitStr string, iter int, iterDir string) (IterCoverage, error) {
	var cov IterCoverage

	taskCovDir := filepath.Join(root, "coverage", machine, fuzzer, corpus.Name, limitStr, fmt.Sprintf("iter_%d", iter))
	covJsonPath := filepath.Join(taskCovDir, "coverage.json")

	// If coverage already exists, load and return
	if fileutils.IsFile(covJsonPath, t.osWrapper) {
		covBytes, err := t.osWrapper.ReadFile(covJsonPath)
		if err == nil {
			if err := json.Unmarshal(covBytes, &cov); err == nil {
				return cov, nil
			}
		}
	}

	// Ensure coverage dir exists
	if err := t.osWrapper.MkdirAll(taskCovDir, 0755); err != nil {
		return cov, fmt.Errorf("failed to create coverage dir: %w", err)
	}

	absTaskCovDir, err := filepath.Abs(taskCovDir)
	if err != nil {
		return cov, err
	}

	absBinDir, err := filepath.Abs(filepath.Join(root, "bin"))
	if err != nil {
		return cov, err
	}

	// Find .profraw files inside the original iteration directory
	profraws, err := findProfrawFiles(t, iterDir)
	if err != nil {
		return cov, fmt.Errorf("failed to scan for .profraw files inside %s: %w", iterDir, err)
	}

	if len(profraws) == 0 {
		return cov, fmt.Errorf("no .profraw file found inside iteration directory '%s' (make sure the experiment ran with coverage enabled)", iterDir)
	}

	// Merge .profraw files using llvm-profdata. We write the merged .profdata
	// into the fuzzer results folder (iterDir) because coverage.py completely
	// clears taskCovDir (shutil.rmtree) on startup, which would delete our merged file!
	llvmProfDataPath := filepath.Join(fileutils.DawnRoot(t.osWrapper), "third_party", "llvm-build", "Release+Asserts", "bin", "llvm-profdata"+fileutils.ExeExt)
	profdataPath := filepath.Join(iterDir, "coverage.profdata")

	absProfdataPath, err := filepath.Abs(profdataPath)
	if err != nil {
		return cov, err
	}

	mergeArgs := []string{"merge", "-o", absProfdataPath, "-sparse=true"}
	mergeArgs = append(mergeArgs, profraws...)
	if _, err := t.runCmd(llvmProfDataPath, mergeArgs...); err != nil {
		return cov, fmt.Errorf("failed to merge .profraw files using %s: %w", llvmProfDataPath, err)
	}

	// Run coverage.py using the already-generated profdata file and pointing the build-dir to our archived binaries directory
	scriptPath := filepath.Join(fileutils.DawnRoot(t.osWrapper), "tools", "code_coverage", "coverage.py")

	// Since we need to run coverage.py, we invoke it via vpython3
	cmdArgs := []string{
		scriptPath,
		fuzzer,
		"--no-component-view",
		"-b", absBinDir,
		"-o", absTaskCovDir,
		"--format", "lcov",
		"-p", absProfdataPath,
	}

	fmt.Printf("Generating coverage for %s/%s (%s) iter %d...\n", fuzzer, corpus.Name, limitStr, iter)
	if _, err := t.runCmd("vpython3", cmdArgs...); err != nil {
		return cov, fmt.Errorf("failed to execute coverage.py: %w", err)
	}

	// Parse generated LCOV file
	lcovFile, err := findLcovFile(t, taskCovDir)
	if err != nil {
		return cov, fmt.Errorf("failed to find generated LCOV file: %w", err)
	}

	lcovBytes, err := t.osWrapper.ReadFile(lcovFile)
	if err != nil {
		return cov, fmt.Errorf("failed to read LCOV file: %w", err)
	}

	cov = parseLcov(string(lcovBytes))

	// Cache result
	covBytes, _ := json.MarshalIndent(cov, "", "  ")
	_ = t.osWrapper.WriteFile(covJsonPath, covBytes, 0644)

	return cov, nil
}

// findLcovFile searches for the first .lcov file within the specified directory.
func findLcovFile(t *taskConfig, dir string) (string, error) {
	// Look recursively for .lcov
	var foundPath string
	err := filepath.Walk(dir, func(path string, info os.FileInfo, err error) error {
		if err != nil {
			return err
		}
		if !info.IsDir() && filepath.Ext(path) == ".lcov" {
			foundPath = path
			return filepath.SkipAll // Stop searching
		}
		return nil
	})
	if err != nil && err != filepath.SkipAll {
		return "", err
	}
	if foundPath == "" {
		return "", fmt.Errorf("no LCOV file found in %s", dir)
	}
	return foundPath, nil
}

// parseLcov parses the content of an LCOV file and categorizes coverage metrics
// into Tint Core, Mesa, and DirectX segments based on file paths.
func parseLcov(content string) IterCoverage {
	lines := strings.Split(content, "\n")
	var currentFile string
	var inTintCore, inMesa, inDx bool

	metrics := map[string]*CoverageStats{
		"tint_core": {},
		"mesa":      {},
		"directx":   {},
	}

	for _, line := range lines {
		line = strings.TrimSpace(line)
		if strings.HasPrefix(line, "SF:") {
			currentFile = strings.TrimPrefix(line, "SF:")
			currentFile = filepath.ToSlash(currentFile)

			inTintCore = strings.Contains(currentFile, "src/tint/") || strings.Contains(currentFile, "src/utils/")
			inMesa = strings.Contains(currentFile, "third_party/mesa/")
			inDx = strings.Contains(currentFile, "third_party/dx") || strings.Contains(currentFile, "third_party/directx")
		} else if strings.HasPrefix(line, "LF:") {
			val, _ := strconv.Atoi(strings.TrimPrefix(line, "LF:"))
			if inTintCore {
				metrics["tint_core"].LinesFound += val
			}
			if inMesa {
				metrics["mesa"].LinesFound += val
			}
			if inDx {
				metrics["directx"].LinesFound += val
			}
		} else if strings.HasPrefix(line, "LH:") {
			val, _ := strconv.Atoi(strings.TrimPrefix(line, "LH:"))
			if inTintCore {
				metrics["tint_core"].LinesHit += val
			}
			if inMesa {
				metrics["mesa"].LinesHit += val
			}
			if inDx {
				metrics["directx"].LinesHit += val
			}
		}
	}

	for _, stats := range metrics {
		if stats.LinesFound > 0 {
			stats.Percentage = (float64(stats.LinesHit) / float64(stats.LinesFound)) * 100.0
		}
	}

	return IterCoverage{
		TintCore: *metrics["tint_core"],
		Mesa:     *metrics["mesa"],
		DirectX:  *metrics["directx"],
	}
}

func findProfrawFiles(t *taskConfig, dir string) ([]string, error) {
	var paths []string
	err := filepath.Walk(dir, func(path string, info os.FileInfo, err error) error {
		if err != nil {
			return err
		}
		if !info.IsDir() && filepath.Ext(path) == ".profraw" {
			paths = append(paths, path)
		}
		return nil
	})
	return paths, err
}

func formatMarkdownTable(headers []string, rows [][]string) string {
	numCols := len(headers)
	colWidths := make([]int, numCols)

	// Calculate column widths from headers
	for i, h := range headers {
		colWidths[i] = utf8.RuneCountInString(h)
	}

	// Calculate column widths from rows
	for _, row := range rows {
		for i, val := range row {
			valLen := utf8.RuneCountInString(val)
			if i < numCols && valLen > colWidths[i] {
				colWidths[i] = valLen
			}
		}
	}

	var sb strings.Builder

	// Write header row
	sb.WriteString("|")
	for i, h := range headers {
		padding := colWidths[i] - utf8.RuneCountInString(h)
		sb.WriteString(" " + h + strings.Repeat(" ", padding) + " |")
	}
	sb.WriteString("\n")

	// Write separator row
	sb.WriteString("|")
	for i := 0; i < numCols; i++ {
		sb.WriteString(" " + strings.Repeat("-", colWidths[i]) + " |")
	}
	sb.WriteString("\n")

	// Write data rows
	for _, row := range rows {
		sb.WriteString("|")
		for i, val := range row {
			padding := 0
			if i < numCols {
				padding = colWidths[i] - utf8.RuneCountInString(val)
			}
			sb.WriteString(" " + val + strings.Repeat(" ", padding) + " |")
		}
		sb.WriteString("\n")
	}

	return sb.String()
}
