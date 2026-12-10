#!/usr/bin/env node
import { readFileSync } from 'node:fs';
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const rates = [44100, 48000, 96000];
const modes = [64, 128, 256, 512, 1024, -1];
const expectedKeys = new Set(rates.flatMap(rate => modes.map(mode => `${rate}:${mode}`)));
const requiredRowNumbers = [
  'p99Cpu', 'maxCpu', 'maxWallThreadCycles', 'maxWallSample', 'maxWallWriterIndex',
  'cpuToWall', 'events', 'samples', 'eventRate', 'p99Wall', 'maxWall', 'dispatchLatenessUs'
];

export class EvidenceError extends Error {
  constructor(code) {
    super(code);
    this.code = code;
  }
}

function fail(code) {
  throw new EvidenceError(code);
}

function finiteNumber(value) {
  return typeof value === 'number' && Number.isFinite(value);
}

function hashText(text) {
  return createHash('sha256').update(text, 'utf8').digest('hex');
}

function parseRawLog(text) {
  const lines = text.split(/\r?\n/);
  const schedule = 'METRIC benchmark_schedule class=MMCSS-Pro-Audio process_priority=Normal host_cadence=sample_clock pitch_semitones=12 denormals=disabled';
  if (lines.filter(line => line === schedule).length !== 1)
    fail('BENCHMARK_SCHEDULE_INVALID');

  const rowPattern = /^METRIC reentrant_benchmark rate=(\d+) mode=(-?\d+) p99_cpu_deadline_ratio=([0-9.eE+-]+) profile=full max_cpu_deadline_ratio=([0-9.eE+-]+) cycles_per_cpu_second=([0-9.eE+-]+) max_wall_thread_cycles=(\d+) max_wall_sample=(\d+) max_wall_writer_index=(\d+) avg_thread_cpu_to_callback_wall=([0-9.eE+-]+) events=(\d+) samples=(\d+) event_rate=([0-9.eE+-]+) callback_shape=one_host_block status=(PASS|FAIL)$/;
  const wallPattern = /^METRIC reentrant_wall_observation rate=(\d+) mode=(-?\d+) p99_deadline_ratio=([0-9.eE+-]+) profile=full max_deadline_ratio=([0-9.eE+-]+) dispatch_lateness_us=([0-9.eE+-]+) status=([A-Z_]+)$/;
  const rows = [];
  const wallRows = [];
  for (const line of lines) {
    if (line.startsWith('METRIC reentrant_benchmark rate=')) {
      const match = line.match(rowPattern);
      if (!match) fail('MALFORMED_BENCHMARK_ROW');
      const [, rate, mode, p99Cpu, maxCpu, cyclesPerCpuSecond, maxWallThreadCycles,
        maxWallSample, maxWallWriterIndex, cpuToWall, events, samples, eventRate, status] = match;
      const row = {
        rate: Number(rate), mode: Number(mode), p99Cpu: Number(p99Cpu), maxCpu: Number(maxCpu),
        cyclesPerCpuSecond: Number(cyclesPerCpuSecond), maxWallThreadCycles: Number(maxWallThreadCycles),
        maxWallSample: Number(maxWallSample), maxWallWriterIndex: Number(maxWallWriterIndex),
        cpuToWall: Number(cpuToWall), events: Number(events), samples: Number(samples),
        eventRate: Number(eventRate), status
      };
      if (Object.values(row).some(value => typeof value === 'number' && !Number.isFinite(value))
          || !['PASS', 'FAIL'].includes(status)
          || row.p99Cpu < 0 || row.maxCpu < row.p99Cpu
          || row.maxWallThreadCycles < 0 || row.maxWallSample < 0 || row.maxWallWriterIndex < 0
          || row.events < 0 || row.samples < row.rate * 30 || row.events > row.samples
          || Math.abs(row.eventRate - row.events / row.samples) > 1e-6)
        fail('INVALID_BENCHMARK_METRICS');
      rows.push(row);
    } else if (line.startsWith('METRIC reentrant_wall_observation rate=')) {
      const match = line.match(wallPattern);
      if (!match) fail('MALFORMED_WALL_OBSERVATION');
      const [, rate, mode, p99Wall, maxWall, dispatchLatenessUs, wallStatus] = match;
      const row = { rate: Number(rate), mode: Number(mode), p99Wall: Number(p99Wall),
        maxWall: Number(maxWall), dispatchLatenessUs: Number(dispatchLatenessUs), wallStatus };
      if ([row.rate, row.mode, row.p99Wall, row.maxWall, row.dispatchLatenessUs].some(value => !Number.isFinite(value))
          || row.p99Wall < 0 || row.maxWall < row.p99Wall || row.dispatchLatenessUs < 0)
        fail('INVALID_WALL_OBSERVATION');
      wallRows.push(row);
    }
  }

  if (rows.length !== 18 || new Set(rows.map(row => `${row.rate}:${row.mode}`)).size !== 18
      || [...expectedKeys].some(key => !rows.some(row => `${row.rate}:${row.mode}` === key)))
    fail('BENCHMARK_MATRIX_INCOMPLETE');
  if (wallRows.length !== 18 || new Set(wallRows.map(row => `${row.rate}:${row.mode}`)).size !== 18
      || [...expectedKeys].some(key => !wallRows.some(row => `${row.rate}:${row.mode}` === key)))
    fail('WALL_OBSERVATION_MATRIX_INCOMPLETE');
  if (lines.filter(line => line === 'METRIC reentrant_benchmark_complete conditions=18 status=PASS').length !== 1)
    fail('BENCHMARK_SUMMARY_NOT_PASS');
  return { rows, wallRows };
}

function validateManifest(manifest, { expectedHead, baseDirectory }) {
  if (!manifest || manifest.schemaVersion !== 1 || manifest.status !== 'PASS'
      || manifest.summaryPresent !== true || manifest.conditionCount !== 18)
    fail('MANIFEST_STATUS_INVALID');
  if (typeof manifest.sourceHead !== 'string' || !/^[a-f0-9]{40}$/i.test(manifest.sourceHead)
      || manifest.sourceHead !== expectedHead)
    fail('SOURCE_HEAD_STALE_OR_MISMATCHED');
  if (!Number.isSafeInteger(manifest.workflowRunId) || manifest.workflowRunId <= 0
      || ![1, 2].includes(manifest.runIndex))
    fail('RUN_IDENTITY_INVALID');
  for (const field of ['testDiagnosticsArtifactSha256', 'vst3ArtifactSha256']) {
    if (typeof manifest[field] !== 'string' || !/^sha256:[a-f0-9]{64}$/i.test(manifest[field]))
      fail('ARTIFACT_DIGEST_INVALID');
  }
  if (typeof manifest.testExecutableSha256 !== 'string' || !/^[a-f0-9]{64}$/i.test(manifest.testExecutableSha256))
    fail('TEST_EXECUTABLE_DIGEST_INVALID');
  if (!manifest.gate || manifest.gate.basis !== 'callback-thread CPU deadline ratio, matching runControlledHostBenchmark acceptance predicate'
      || manifest.gate.p99Max !== 0.5 || manifest.gate.maxMax !== 0.8 || manifest.gate.pass !== true)
    fail('GATE_DEFINITION_INVALID');
  if (!Array.isArray(manifest.rows) || manifest.rows.length !== 18)
    fail('MANIFEST_MATRIX_INCOMPLETE');

  const keys = new Set();
  for (const row of manifest.rows) {
    if (!row || !Number.isInteger(row.rate) || !Number.isInteger(row.mode)) fail('MANIFEST_ROW_INVALID');
    const key = `${row.rate}:${row.mode}`;
    if (!expectedKeys.has(key) || row.key !== key || keys.has(key)) fail('MANIFEST_CONDITION_INVALID');
    keys.add(key);
    if (requiredRowNumbers.some(field => !finiteNumber(row[field]))) fail('MANIFEST_METRIC_INVALID');
    if (row.status !== 'PASS' || row.p99Cpu < 0 || row.maxCpu < row.p99Cpu
        || row.events < 0 || row.samples < row.rate * 30 || row.events > row.samples
        || Math.abs(row.eventRate - row.events / row.samples) > 1e-6)
      fail('MANIFEST_METRIC_INVALID');
    if (row.p99Cpu > 0.5 || row.maxCpu > 0.8) fail('REALTIME_DEADLINE_EXCEEDED');
  }
  if (keys.size !== 18) fail('MANIFEST_MATRIX_INCOMPLETE');

  if (typeof manifest.rawLogPath !== 'string' || !manifest.rawLogPath.trim()) fail('RAW_LOG_PATH_INVALID');
  const rawPath = path.resolve(baseDirectory, manifest.rawLogPath);
  let rawLog;
  try { rawLog = readFileSync(rawPath, 'utf8'); } catch { fail('RAW_LOG_MISSING'); }
  if (typeof manifest.rawLogSha256 !== 'string' || !/^[a-f0-9]{64}$/i.test(manifest.rawLogSha256)
      || hashText(rawLog) !== manifest.rawLogSha256.toLowerCase()) fail('RAW_LOG_SHA256_MISMATCH');
  const rawEvidence = parseRawLog(rawLog);
  const rawByKey = new Map(rawEvidence.rows.map(row => [`${row.rate}:${row.mode}`, row]));
  const wallByKey = new Map(rawEvidence.wallRows.map(row => [`${row.rate}:${row.mode}`, row]));
  for (const row of manifest.rows) {
    const raw = rawByKey.get(row.key);
    const wall = wallByKey.get(row.key);
    if (!raw || raw.p99Cpu !== row.p99Cpu || raw.maxCpu !== row.maxCpu
        || raw.maxWallThreadCycles !== row.maxWallThreadCycles || raw.maxWallSample !== row.maxWallSample
        || raw.maxWallWriterIndex !== row.maxWallWriterIndex || raw.cpuToWall !== row.cpuToWall
        || raw.events !== row.events || raw.samples !== row.samples || raw.eventRate !== row.eventRate
        || raw.status !== row.status || !wall || wall.p99Wall !== row.p99Wall
        || wall.maxWall !== row.maxWall || wall.dispatchLatenessUs !== row.dispatchLatenessUs
        || wall.wallStatus !== row.wallStatus)
      fail('MANIFEST_RAW_LOG_MISMATCH');
  }
  return { runId: `${manifest.workflowRunId}:${manifest.runIndex}`, sourceHead: manifest.sourceHead,
    workflowRunId: manifest.workflowRunId, runIndex: manifest.runIndex, rawLogPath: rawPath,
    rawLogSha256: manifest.rawLogSha256.toLowerCase(), rows: manifest.rows.map(row => ({ ...row })) };
}

export function validatePerformanceRuns(manifests, options) {
  if (!Array.isArray(manifests) || manifests.length !== 2) fail('EXACTLY_TWO_RUNS_REQUIRED');
  const runs = manifests.map(manifest => validateManifest(manifest, options));
  if (runs[0].runId === runs[1].runId || runs[0].runIndex === runs[1].runIndex)
    fail('RUN_IDENTITIES_NOT_DISTINCT');
  if (runs[0].workflowRunId !== runs[1].workflowRunId
      || runs[0].sourceHead !== runs[1].sourceHead)
    fail('RUN_PAIR_SOURCE_MISMATCH');
  for (const field of ['testDiagnosticsArtifactSha256', 'vst3ArtifactSha256', 'testExecutableSha256']) {
    if (manifests[0][field] !== manifests[1][field]) fail('RUN_PAIR_ARTIFACT_MISMATCH');
  }
  return { pass: true, sourceHead: runs[0].sourceHead, runCount: runs.length,
    conditionCountPerRun: 18, gate: { p99Max: 0.5, maxMax: 0.8 }, runs };
}

function parseArgs(args) {
  if (args.length !== 4 || args[0] !== '--run' || args[2] !== '--run') fail('USAGE: --run <manifest.json> --run <manifest.json>');
  return [args[1], args[3]];
}

if (process.argv[1] && path.resolve(process.argv[1]) === path.resolve(fileURLToPath(import.meta.url))) {
  try {
    const manifestPaths = parseArgs(process.argv.slice(2));
    const expectedHead = execFileSync('git', ['rev-parse', 'HEAD'], { encoding: 'utf8' }).trim();
    const manifests = manifestPaths.map(file => JSON.parse(readFileSync(file, 'utf8')));
    const result = validatePerformanceRuns(manifests, { expectedHead, baseDirectory: process.cwd() });
    console.log(JSON.stringify(result));
  } catch (error) {
    console.error(`BRAVO_PERFORMANCE_EVIDENCE_FAIL ${error.code ?? 'INVALID_EVIDENCE'}`);
    process.exitCode = 1;
  }
}
