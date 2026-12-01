"""Shared benchmark modes and compiler flags."""
from pathlib import Path
import sys
import unittest

SCRIPTS = Path(__file__).resolve().parents[1] / 'scripts'
sys.path.insert(0, str(SCRIPTS))
from ptsan_ci_config import benchmark_flags, multisource_command
from ptsan_ci_modes import BASELINES, ID32_MODES, MODES, CONFIGURATIONS, selected_modes


class ConfigurationTests(unittest.TestCase):
    def test_candidate_validation_is_manual_only(self):
        workflow = (SCRIPTS.parent / 'workflows/ptsan-candidate.yml').read_text()
        self.assertIn('on:\n  workflow_dispatch:', workflow)
        self.assertNotIn('\n  push:', workflow)
        self.assertIn('ptsan-private-candidate-${{ github.ref }}', workflow)
        self.assertNotIn('instrumented_glibc:', workflow)
        self.assertIn('needs: correctness_software', workflow)
        self.assertIn("needs.correctness_lam.result == 'success'", workflow)
        self.assertIn('needs: [correctness_id32, correctness_software, correctness_lam, performance_lam]', workflow)

    def test_workflows_build_all_default_targets(self):
        for workflow, step, targets in (
                ('ptsan-ci.yml', 'Build default targets and validation runtimes', ' all ptsan-validate'),
                ('ptsan-performance.yml', 'Configure and build all default targets', '')):
            source = (SCRIPTS.parent / 'workflows' / workflow).read_text()
            section = source.split(f'- name: {step}', 1)[1].split('\n      - name:', 1)[0]
            invocation, = [line.strip() for line in section.splitlines()
                           if line.strip().startswith('ninja ')]
            self.assertEqual(invocation.removesuffix(' \\'),
                             'ninja -C "$BUILD_DIR" -j"$(nproc)"' + targets)

    def test_workflows_copy_pinned_local_libc_sources(self):
        workflows = SCRIPTS.parent / 'workflows'
        revision = '9fa28ece75d8a2191de7c5bb53bed224c5947417'
        for name in ('ptsan-ci.yml', 'ptsan-performance.yml'):
            workflow = (workflows / name).read_text()
            self.assertIn('MUSL_SOURCE: /home/ptsan-ci/sources/musl', workflow)
            self.assertIn(revision, workflow)
            self.assertIn('describe --tags --exact-match', workflow)
            self.assertIn('status --porcelain --untracked-files=all', workflow)
            self.assertIn('cp -a "$MUSL_SOURCE" "$BUILD_DIR/musl-src"', workflow)
            self.assertNotIn('https://git.musl-libc.org', workflow)
            self.assertIn('GLIBC_SOURCE: /home/ptsan-ci/sources/glibc', workflow)
            self.assertIn('f762ccf84f122d1354f103a151cba8bde797d521', workflow)
            self.assertIn('cp -a "$GLIBC_SOURCE" "$BUILD_DIR/glibc-src"', workflow)

    def test_correctness_all_groups_use_the_selected_matrix_group(self):
        workflow = (SCRIPTS.parent / 'workflows/ptsan-ci.yml').read_text()
        self.assertIn('options: [software, lam, id32, all]', workflow)
        self.assertIn('CI_GROUP: ${{ matrix.group }}', workflow)
        self.assertNotIn('inputs.glibc', workflow)
        self.assertIn('max-parallel: 1', workflow)
        self.assertIn('fail-fast: false', workflow)
        self.assertIn('["software", "lam", "id32"]', workflow)
        self.assertIn('["software", "id32"]', workflow)
        self.assertNotIn('instrumented-glibc-', workflow)
        self.assertIn('name: ptsan-ci-${{ matrix.group }}-', workflow)
        for name in ('Require working LAM_U48',
                     'Fetch Fleetbench and pinned Bazel',
                     'Run host-libc regressions',
                     'Check selected runtime and C++ dependencies'):
            section = workflow.split(f'- name: {name}', 1)[1]
            section = section.split('\n      - name:', 1)[0]
            if name != 'Check selected runtime and C++ dependencies':
                self.assertIn('matrix.group', section)
            self.assertNotIn('inputs.group', section)
        self.assertIn('- name: Run instrumented glibc regressions', workflow)
        self.assertIn('- name: Copy pinned glibc source', workflow)

    def test_correctness_workflow_can_select_benchmark_suite(self):
        workflow = (SCRIPTS.parent / 'workflows/ptsan-ci.yml').read_text()
        self.assertIn('options: [all, multisource, spec, fleetbench]', workflow)
        self.assertIn('default: all', workflow)

        steps = {
            'multisource': (
                'Fetch LLVM test-suite source',
                'Build MultiSource benchmarks',
                'Validate MultiSource with system glibc',
                'Validate MultiSource with ${{ env.NONSTRICT_MODE }}',
                'Validate MultiSource with ${{ env.STRICT_MODE }}',
                'Validate MultiSource with ${{ env.GLIBC_NONSTRICT_MODE }}',
                'Validate MultiSource with ${{ env.GLIBC_STRICT_MODE }}',
            ),
            'spec': (
                'Check SPEC installation access',
                'Build SPEC benchmarks',
                'Validate SPEC test inputs with system glibc',
                'Validate SPEC test inputs with ${{ env.NONSTRICT_MODE }}',
                'Validate SPEC test inputs with ${{ env.STRICT_MODE }}',
                'Validate SPEC test inputs with ${{ env.GLIBC_NONSTRICT_MODE }}',
                'Validate SPEC test inputs with ${{ env.GLIBC_STRICT_MODE }}',
                'Validate SPEC ref inputs',
            ),
            'fleetbench': (
                'Fetch Fleetbench and pinned Bazel',
                'Build Fleetbench',
                'Validate Fleetbench',
            ),
        }
        for suite, names in steps.items():
            for name in names:
                section = workflow.split(f'- name: {name}', 1)[1]
                section = section.split('\n      - name:', 1)[0]
                self.assertIn(f"inputs.suite == '{suite}'", section)

    def test_cpu_pinning_is_performance_only(self):
        correctness = (SCRIPTS.parent / 'workflows/ptsan-ci.yml').read_text()
        self.assertNotIn('taskset', correctness)
        for name in ('ptsan-multisource.py', 'ptsan-spec.py', 'ptsan_fleetbench.py'):
            self.assertNotIn('sched_setaffinity', (SCRIPTS / name).read_text())

        performance = (SCRIPTS.parent / 'workflows/ptsan-performance.yml').read_text()
        self.assertIn("PERF_CPU: '3'", performance)
        self.assertIn('os.sched_setaffinity(0, {cpu})',
                      (SCRIPTS / 'ptsan-performance.py').read_text())

    def test_runtime_validation_is_only_in_correctness_flags(self):
        for mode in MODES:
            flags = benchmark_flags(mode, runtime_validate=True)[1]
            self.assertIn('-fsanitize-ptsan-runtime-validate', flags)
        for mode in BASELINES + MODES:
            flags = benchmark_flags(mode)[1]
            self.assertNotIn('-fsanitize-ptsan-runtime-validate', flags)

    def test_stack_temporal_policy_in_multisource(self):
        for mode in MODES:
            for validate in (False, True):
                with self.subTest(mode=mode, validate=validate):
                    command = multisource_command(Path('/build'), Path('/source'),
                                                  Path('/output'), mode,
                                                  runtime_validate=validate)
                    temporal = 1
                    for language in ('C', 'CXX'):
                        flags, = [arg for arg in command
                                  if arg.startswith(f'-DCMAKE_{language}_FLAGS=')]
                        self.assertIn(f'-ptsan-stack-temporal-safety={temporal}', flags)
                        self.assertNotIn(f'-ptsan-stack-temporal-safety={1 - temporal}', flags)

    def test_workflows_enable_id32_stack_temporal_in_dependencies(self):
        for name in ('ptsan-ci.yml', 'ptsan-performance.yml'):
            workflow = (SCRIPTS.parent / 'workflows' / name).read_text()
            self.assertIn('-DPTSAN_ID32_STACK_TEMPORAL_SAFETY=1', workflow)

    def test_all_modes_include_instrumented_glibc(self):
        self.assertEqual(selected_modes('all'), MODES)
        for group, suffix in (('software', ''), ('lam', '-lam'), ('id32', '-id32')):
            modes = selected_modes(group)
            self.assertEqual(len(modes), 5)
            self.assertEqual(modes[3:], ('glibc-instrumented' + suffix,
                                         'glibc-instrumented-nonstrict' + suffix))

    def test_encoding_groups_test_static_and_shared_instrumented_glibc(self):
        workflow = (SCRIPTS.parent / 'workflows/ptsan-ci.yml').read_text()
        performance = (SCRIPTS.parent / 'workflows/ptsan-performance.yml').read_text()
        for group, modes in (
                ('software', 'strict;nonstrict;strict-shared;nonstrict-shared'),
                ('lam', 'strict-lam;nonstrict-lam;strict-lam-shared;nonstrict-lam-shared'),
                ('id32', 'id32-strict;id32-nonstrict;id32-strict-shared;id32-nonstrict-shared')):
            self.assertIn(f"matrix.group == '{group}' && '{modes}'", workflow)
        for group, modes in (
                ('software', 'strict-shared;nonstrict-shared'),
                ('lam', 'strict-lam-shared;nonstrict-lam-shared'),
                ('id32', 'id32-strict-shared;id32-nonstrict-shared')):
            self.assertIn(f"{group}) glibc_modes='{modes}'", performance)
        self.assertIn("matrix.group == 'lam'", workflow.split(
            '- name: Require working LAM_U48', 1)[1].split('\n      - name:', 1)[0])

    def test_id32_modes_use_matching_configs(self):
        self.assertEqual(selected_modes('id32')[:3], ID32_MODES)
        self.assertEqual(len(selected_modes('lam')), 5)
        for mode in ID32_MODES:
            config = CONFIGURATIONS[mode]
            self.assertTrue(config.id32)
            self.assertIn('id32', config.cxx)
            self.assertNotIn('lam', config.cxx)

    def test_id32_runtime_smokes_expect_full_width_indices(self):
        workflow = (SCRIPTS.parent / 'workflows/ptsan-ci.yml').read_text()
        section = workflow.split(
            '- name: Check selected runtime and C++ dependencies', 1)[1]
        section = section.split('\n      - name:', 1)[0]
        self.assertIn('id_bits=32', section)
        self.assertNotIn('id_bits=31', section)
        self.assertIn('id_bits=15', section)
        self.assertIn('stack_temporal=1', section)
        self.assertIn('glibc-id32-nonstrict', section)
        self.assertIn('glibc-id32-strict', section)
        self.assertIn('glibc-id32-nonstrict-shared', section)
        self.assertIn('glibc-id32-strict-shared', section)
        self.assertIn('configs=(glibc-nonstrict glibc-strict', section)
        self.assertIn('glibc-nonstrict-lam glibc-strict-lam', section)
        self.assertIn('glibc-nonstrict-lam-shared glibc-strict-lam-shared', section)
        self.assertIn('-ptsan-stack-temporal-safety="$stack_temporal"', section)


if __name__ == '__main__':
    unittest.main()
