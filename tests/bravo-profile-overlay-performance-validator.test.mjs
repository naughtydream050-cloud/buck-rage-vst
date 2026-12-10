import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { validatePerformanceRuns } from '../scripts/bravo-profile-overlay-performance.mjs';

const rates = [44100, 48000, 96000];
const modes = [64, 128, 256, 512, 1024, -1];
const sourceHead = 'd2070e9979173c7f170772266a2301e36a0e4889';
const sha256 = value => createHash('sha256').update(value).digest('hex');

function createFixture({ p99Cpu = 0.2, maxCpu = 0.4 } = {}) {
  const directory = mkdtempSync(path.join(os.tmpdir(), 'bravo-perf-evidence-'));
  const manifests = [1, 2].map(runIndex => {
    const rows = rates.flatMap(rate => modes.map(mode => {
      const samples = rate * 30;
      const events = Math.floor(samples * 0.996094);
      return {
        key: `${rate}:${mode}`, rate, mode, p99Cpu, maxCpu,
        maxWallThreadCycles: 100000, maxWallSample: 1000, maxWallWriterIndex: 1000,
        cpuToWall: 0.9, events, samples, eventRate: events / samples,
        status: 'PASS', p99Wall: 0.3, maxWall: 0.7, dispatchLatenessUs: 100,
        wallStatus: 'WITHIN_DEADLINE'
      };
    }));
    const logRows = rows.map(row => `METRIC reentrant_benchmark rate=${row.rate} mode=${row.mode} p99_cpu_deadline_ratio=${row.p99Cpu} profile=full max_cpu_deadline_ratio=${row.maxCpu} cycles_per_cpu_second=2893960000 max_wall_thread_cycles=${row.maxWallThreadCycles} max_wall_sample=${row.maxWallSample} max_wall_writer_index=${row.maxWallWriterIndex} avg_thread_cpu_to_callback_wall=${row.cpuToWall} events=${row.events} samples=${row.samples} event_rate=${row.eventRate} callback_shape=one_host_block status=${row.status}`);
    const wallRows = rows.map(row => `METRIC reentrant_wall_observation rate=${row.rate} mode=${row.mode} p99_deadline_ratio=${row.p99Wall} profile=full max_deadline_ratio=${row.maxWall} dispatch_lateness_us=${row.dispatchLatenessUs} status=${row.wallStatus}`);
    const rawLog = [
      'METRIC benchmark_schedule class=MMCSS-Pro-Audio process_priority=Normal host_cadence=sample_clock pitch_semitones=12 denormals=disabled',
      ...logRows,
      ...wallRows,
      'METRIC reentrant_benchmark_complete conditions=18 status=PASS', ''
    ].join('\n');
    const rawLogPath = path.join(directory, `run-${runIndex}.log`);
    writeFileSync(rawLogPath, rawLog);
    return {
      schemaVersion: 1,
      sourceHead,
      workflowRunId: 48648863811,
      testDiagnosticsArtifactSha256: `sha256:${'1'.repeat(64)}`,
      vst3ArtifactSha256: `sha256:${'2'.repeat(64)}`,
      testExecutableSha256: '3'.repeat(64),
      runIndex,
      rawLogPath,
      rawLogSha256: sha256(rawLog),
      conditionCount: 18,
      gate: {
        basis: 'callback-thread CPU deadline ratio, matching runControlledHostBenchmark acceptance predicate',
        p99Max: 0.5, maxMax: 0.8, pass: true
      },
      rows,
      summaryPresent: true,
      status: 'PASS'
    };
  });
  return { directory, manifests };
}

function validate(manifests, directory) {
  return validatePerformanceRuns(manifests, { expectedHead: sourceHead, baseDirectory: directory });
}

test('accepts and reports both full same-source 18-condition runs', () => {
  const fixture = createFixture();
  try {
    const result = validate(fixture.manifests, fixture.directory);
    assert.equal(result.pass, true);
    assert.equal(result.sourceHead, sourceHead);
    assert.deepEqual(result.runs.map(run => run.runIndex), [1, 2]);
    assert.deepEqual(result.runs.map(run => run.rows.length), [18, 18]);
    assert.equal(result.runs[0].rows[17].key, '96000:-1');
  } finally { rmSync(fixture.directory, { recursive: true, force: true }); }
});

test('rejects a raw-log SHA mismatch', () => {
  const fixture = createFixture();
  try {
    fixture.manifests[0].rawLogSha256 = '0'.repeat(64);
    assert.throws(() => validate(fixture.manifests, fixture.directory), { code: 'RAW_LOG_SHA256_MISMATCH' });
  } finally { rmSync(fixture.directory, { recursive: true, force: true }); }
});

test('rejects duplicate run identities', () => {
  const fixture = createFixture();
  try {
    fixture.manifests[1].runIndex = fixture.manifests[0].runIndex;
    assert.throws(() => validate(fixture.manifests, fixture.directory), { code: 'RUN_IDENTITIES_NOT_DISTINCT' });
  } finally { rmSync(fixture.directory, { recursive: true, force: true }); }
});

test('rejects a missing condition row', () => {
  const fixture = createFixture();
  try {
    fixture.manifests[0].rows.pop();
    assert.throws(() => validate(fixture.manifests, fixture.directory), { code: 'MANIFEST_MATRIX_INCOMPLETE' });
  } finally { rmSync(fixture.directory, { recursive: true, force: true }); }
});

test('rejects a duplicate condition row', () => {
  const fixture = createFixture();
  try {
    fixture.manifests[0].rows[1] = { ...fixture.manifests[0].rows[0] };
    assert.throws(() => validate(fixture.manifests, fixture.directory), { code: 'MANIFEST_CONDITION_INVALID' });
  } finally { rmSync(fixture.directory, { recursive: true, force: true }); }
});

test('rejects malformed benchmark metrics even with a refreshed raw-log SHA', () => {
  const fixture = createFixture();
  try {
    const original = fixture.manifests[0];
    const text = requireText(original.rawLogPath).replace('p99_cpu_deadline_ratio=0.2', 'p99_cpu_deadline_ratio=NaN');
    writeFileSync(original.rawLogPath, text);
    original.rawLogSha256 = sha256(text);
    assert.throws(() => validate(fixture.manifests, fixture.directory), { code: 'MALFORMED_BENCHMARK_ROW' });
  } finally { rmSync(fixture.directory, { recursive: true, force: true }); }
});

test('accepts p99 exactly at 0.50 and rejects values above it', () => {
  for (const [value, accepted] of [[0.5, true], [0.500001, false]]) {
    const fixture = createFixture({ p99Cpu: value, maxCpu: 0.6 });
    try {
      if (accepted) assert.equal(validate(fixture.manifests, fixture.directory).pass, true);
      else assert.throws(() => validate(fixture.manifests, fixture.directory), { code: 'REALTIME_DEADLINE_EXCEEDED' });
    } finally { rmSync(fixture.directory, { recursive: true, force: true }); }
  }
});

test('accepts max exactly at 0.80 and rejects values above it', () => {
  for (const [value, accepted] of [[0.8, true], [0.800001, false]]) {
    const fixture = createFixture({ p99Cpu: 0.4, maxCpu: value });
    try {
      if (accepted) assert.equal(validate(fixture.manifests, fixture.directory).pass, true);
      else assert.throws(() => validate(fixture.manifests, fixture.directory), { code: 'REALTIME_DEADLINE_EXCEEDED' });
    } finally { rmSync(fixture.directory, { recursive: true, force: true }); }
  }
});

test('rejects stale source-head evidence', () => {
  const fixture = createFixture();
  try {
    fixture.manifests[1].sourceHead = 'a'.repeat(40);
    assert.throws(() => validate(fixture.manifests, fixture.directory), { code: 'SOURCE_HEAD_STALE_OR_MISMATCHED' });
  } finally { rmSync(fixture.directory, { recursive: true, force: true }); }
});

test('retains an adverse wall-scheduling observation instead of filtering the row', () => {
  const fixture = createFixture();
  try {
    const manifest = fixture.manifests[0];
    const row = manifest.rows.find(candidate => candidate.key === '96000:128');
    row.wallStatus = 'OS_OR_HOST_SCHEDULING_OBSERVED';
    let text = readFileSync(manifest.rawLogPath, 'utf8');
    text = text.replace('rate=96000 mode=128 p99_deadline_ratio=0.3 profile=full max_deadline_ratio=0.7 dispatch_lateness_us=100 status=WITHIN_DEADLINE',
      'rate=96000 mode=128 p99_deadline_ratio=0.3 profile=full max_deadline_ratio=0.7 dispatch_lateness_us=100 status=OS_OR_HOST_SCHEDULING_OBSERVED');
    writeFileSync(manifest.rawLogPath, text);
    manifest.rawLogSha256 = sha256(text);
    const result = validate(fixture.manifests, fixture.directory);
    assert.equal(result.runs[0].rows.find(candidate => candidate.key === '96000:128').wallStatus,
      'OS_OR_HOST_SCHEDULING_OBSERVED');
  } finally { rmSync(fixture.directory, { recursive: true, force: true }); }
});

function requireText(file) {
  return readFileSync(file, 'utf8');
}
