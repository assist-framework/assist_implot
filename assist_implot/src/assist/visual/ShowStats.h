#pragma once

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include <assist/core/helper/AdvancedTimer.h>
#include <assist/core/helper/Scheduler.h>
#include <assist/core/model/Base.h>
#include <assist/visual/custom_gui/BaseCustomGUI.h>
#include <assist/visual/widget/WidgetFactory.h>
#include <assist/visual/ProfilerRunInspector.h>
#include <implot.h>

namespace assist::visual {

/**
 * Scientific front-end for AdvancedTimer (single-window tabbed profiler).
 *
 * This GUI never defines profiler boundaries itself. It configures the core,
 * reads immutable snapshots and visualizes them. This makes GUI rendering,
 * Python bindings, Markdown export and automated performance tests consume the
 * same timing data.
 */
class ShowStats : public BaseCustomGUI {
public:
    using Timer = assist::core::helper::AdvancedTimer;
    using Snapshot = Timer::Snapshot;
    using SnapshotPtr = Timer::SnapshotPtr;
    using TimerStats = Timer::TimerStats;
    using ValueStats = Timer::ValueStats;
    using TimelineRecord = Timer::TimelineRecord;
    using CaptureConfig = Timer::CaptureConfig;

    // Historical parameters are retained where practical so existing scenes do
    // not lose their serialized settings. d_filer / d_draw_graph /
    // d_show_previous are no longer used to alter profiler statistics.
    Params<std::set<std::string>> d_filer;
    Params<double> d_ellapsed;
    Params<unsigned> d_history_capacity;
    Params<unsigned> d_compare_capacity;
    Params<bool> d_autofit;
    Params<bool> d_timeline;
    Params<bool> d_draw_graph;
    Params<bool> d_update;
    Params<bool> d_show_previous;
    Params<int> d_min_level;
    Params<int> d_max_level;
    Params<int> d_timeline_level;
    Params<std::string> d_selected_timer;
    Params<std::string> d_export_file;

    // New capture configuration parameters.
    Params<bool> d_scope_subtree;
    Params<std::string> d_scope_timer;
    Params<bool> d_window_calls;
    Params<std::string> d_trigger_timer;
    Params<unsigned> d_trigger_calls;
    Params<std::string> d_run_label;

    ShowStats()
        : d_filer(_init("filer", "Legacy display filter"))
        , d_ellapsed(_init(1000.0, "ellapsed", "Duration capture window in milliseconds"))
        , d_history_capacity(_init(120u, "history_size", "Completed profiler captures retained"))
        , d_compare_capacity(_init(10u, "compare_history", "Number of recent profiler captures kept for inspection"))
        , d_autofit(_init(true, "autofit", "Automatically fit profiler plots"))
        , d_timeline(_init(true, "timeline", "Retain raw timeline events"))
        , d_draw_graph(_init(true, "show_graphs", "Legacy graph display setting"))
        , d_update(_init(true, "update", "Capture the selected thread"))
        , d_show_previous(_init(false, "show_previous", "Legacy previous-capture setting"))
        , d_min_level(_init(0, "min_level", "Minimum timer nesting level displayed"))
        , d_max_level(_init(12, "max_level", "Maximum timer nesting level displayed"))
        , d_timeline_level(_init(0, "timeline_level", "Nesting level shown in the timeline relative to selected call"))
        , d_selected_timer(_init(std::string(), "selected_timer", "Selected timer path"))
        , d_export_file(_init(std::string("assist_stats.md"), "export_file", "Markdown profiler lab notebook"))
        , d_scope_subtree(_init(false, "scope_subtree", "Measure only one timer subtree"))
        , d_scope_timer(_init(std::string("Sofa"), "scope_timer", "Root timer label/path for subtree captures"))
        , d_window_calls(_init(false, "window_calls", "End captures after N trigger calls"))
        , d_trigger_timer(_init(std::string("Sofa"), "trigger_timer", "Timer label/path used as capture boundary"))
        , d_trigger_calls(_init(100u, "trigger_calls", "Calls per capture"))
        , d_run_label(_init(std::string(), "run_label", "Human-readable run label")) {
        m_selected_id = std::thread::id{};
        m_timer_filter[0] = '\0';
        m_value_filter[0] = '\0';
    }

    ~ShowStats() override = default;

    void draw(MainWindow *) override {
        drawGlobalToolbar();

        const std::vector<Timer::ThreadInfo> threads = Timer::getThreadInfos();
        if (threads.empty()) {
            ImGui::Separator();
            ImGui::TextDisabled("No instrumented thread has called AdvancedTimer yet.");
            drawIndependentInspector();
            return;
        }

        ensureSelectedThread(threads);
        if (!drawThreadSelector(threads)) {
            drawIndependentInspector();
            return;
        }

        const Timer::ThreadInfo * info = findThreadInfo(threads, m_selected_id);
        if (!info) {
            drawIndependentInspector();
            return;
        }

        if (!m_editor_valid)
            loadEditor(info->config);

        // The last completed snapshot is also used to populate timer selectors.
        // Capture controls therefore never require the user to type a timer name.
        const SnapshotPtr snapshot = Timer::getLatestSnapshot(m_selected_id);
        archiveCompletedCaptures(m_selected_id);

        drawCaptureConfiguration(*info, snapshot.get());
        drawCaptureStatus(*info);

        if (!snapshot) {
            ImGui::Separator();
            ImGui::TextDisabled("Waiting for the first completed capture...");
            drawAuxiliaryWindows(nullptr);
            drawIndependentInspector();
            return;
        }

        if (m_selected_row_path.empty()) {
            const std::string preferred = defaultAnalysisPath(*snapshot);
            if (!preferred.empty()) {
                m_selected_row_path = preferred;
                d_selected_timer.setValue(preferred);
            }
            else if (const TimerStats * hottest = hottestTimer(*snapshot)) {
                m_selected_row_path = hottest->path;
                d_selected_timer.setValue(hottest->path);
            }
        }

        initializeAnalysisDefaults(*snapshot);

        // Preserve the complete, original ShowStats diagnostics by default.
        // Multi-run inspection augments, never replaces, the live profiler.
        drawSummary(*snapshot);
        drawActionToolbar(*snapshot);
        drawMainTabs(*snapshot);
        handleCopyShortcut(*snapshot);
        drawAuxiliaryWindows(snapshot.get());
        drawIndependentInspector();
    }

private:
    enum class HotspotMetric {
        SelfTotal,
        InclusiveTotal,
        Mean,
        Max,
        StdDev,
        Calls
    };

    static const char * scopeName(Timer::CaptureScope scope) {
        return scope == Timer::CaptureScope::WholeThread
                   ? "Whole thread"
                   : "Timer subtree";
    }

    static const char * windowName(Timer::WindowMode mode) {
        return mode == Timer::WindowMode::Duration
                   ? "Duration"
                   : "Trigger calls";
    }

    void drawGlobalToolbar() {
        bool global = Timer::isActivatedTimer();
        if (ImGui::Checkbox("Profiler enabled", &global)) {
            if (global) Timer::activateTimer();
            else Timer::desactivateTimer();
        }

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::Text("Scheduler: %d FPS", core::helper::Scheduler::getFPS());

        ImGui::SameLine();
        ImGui::TextDisabled("Capture boundaries are independent from GUI refresh.");
        ImGui::SameLine();
        if(ImGui::Button("Open comparison window"))m_open_inspector=true;
    }

    // All source mutation stays in ShowStats; the viewer consumes only const
    // archived captures. Existing AdvancedTimer double buffers are untouched.
    void drawCaptureArchiveControls() {
        int count=static_cast<int>(std::min(d_compare_capacity.getValue(),1000u));
        ImGui::SetNextItemWidth(85.0f);
        if(ImGui::InputInt("Keep last periods",&count)) {
            count=std::clamp(count,1,1000);
            d_compare_capacity.setValue(static_cast<unsigned>(count));
            m_saved_runs.retainNewestMatching("advanced-timer/",
                static_cast<std::size_t>(count));
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%zu captures; %zu total runs",
            m_saved_runs.matchingCount("advanced-timer/"),m_saved_runs.runs().size());
    }
    void archiveCompletedCaptures(const std::thread::id& thread_id) {
        // AdvancedTimer publishes immutable double-buffer snapshots into a
        // bounded history. Draining history (not just latest) prevents skipped
        // periods when capture cadence is faster than ImGui redraw cadence.
        auto& latest=m_last_archived_index[thread_id];
        for(const auto& snapshot:Timer::getSnapshotHistory(thread_id)) {
            if(!snapshot || snapshot->capture.index<=latest)continue;
            const auto next=toComparisonRun(*snapshot);
            m_saved_runs.upsert(next);
            latest=snapshot->capture.index;
            m_saved_runs.retainNewestMatching("advanced-timer/",
                std::max<std::size_t>(1,d_compare_capacity.getValue()));
        }
    }
    void drawIndependentInspector() {
        m_run_inspector.drawWindow("Profiler capture inspector",&m_open_inspector,
                                   m_saved_runs,&m_action_status);
    }

    void ensureSelectedThread(const std::vector<Timer::ThreadInfo> & threads) {
        if (findThreadInfo(threads, m_selected_id))
            return;
        m_selected_id = threads.front().id;
        m_editor_valid = false;
    }

    bool drawThreadSelector(const std::vector<Timer::ThreadInfo> & threads) {
        const Timer::ThreadInfo * selected = findThreadInfo(threads, m_selected_id);
        if (!selected)
            return false;

        // Most ASSIST scenes only profile one instrumented thread. In that case a
        // combo box is pure noise: show the name as information, not as a setting.
        if (threads.size() == 1) {
            ImGui::SameLine();
            ImGui::TextDisabled("Thread: %s", selected->name.c_str());
            return true;
        }

        ImGui::SameLine();
        ImGui::SetNextItemWidth(220.0f);
        if (ImGui::BeginCombo("Thread", selected->name.c_str())) {
            for (const auto & thread : threads) {
                const bool is_selected = thread.id == m_selected_id;
                if (ImGui::Selectable(thread.name.c_str(), is_selected)) {
                    m_selected_id = thread.id;
                    m_editor_valid = false;
                    m_selected_row_path.clear();
                    m_distribution_root_path.clear();
                    m_frame_root_path.clear();
                    m_frame_parent_path.clear();
                    m_timeline_root_path.clear();
                    m_baseline.reset();
                }
                if (is_selected)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        return true;
    }

    void loadEditor(const CaptureConfig & cfg) {
        m_editor = cfg;
        m_editor_valid = true;
        m_editor_dirty = false;

        d_ellapsed.setValue(cfg.duration_ms);
        d_history_capacity.setValue(cfg.history_capacity);
        d_timeline.setValue(cfg.keep_timeline);
        d_scope_subtree.setValue(cfg.scope == Timer::CaptureScope::TimerSubtree);
        d_scope_timer.setValue(cfg.scope_timer);
        d_window_calls.setValue(cfg.window == Timer::WindowMode::TriggerCalls);
        d_trigger_timer.setValue(cfg.trigger_timer);
        d_trigger_calls.setValue(static_cast<unsigned>(cfg.trigger_calls));
        d_run_label.setValue(cfg.run_label);
    }

    void persistEditorParams() {
        d_ellapsed.setValue(m_editor.duration_ms);
        d_history_capacity.setValue(m_editor.history_capacity);
        d_timeline.setValue(m_editor.keep_timeline);
        d_scope_subtree.setValue(m_editor.scope == Timer::CaptureScope::TimerSubtree);
        d_scope_timer.setValue(m_editor.scope_timer);
        d_window_calls.setValue(m_editor.window == Timer::WindowMode::TriggerCalls);
        d_trigger_timer.setValue(m_editor.trigger_timer);
        d_trigger_calls.setValue(static_cast<unsigned>(m_editor.trigger_calls));
        d_run_label.setValue(m_editor.run_label);
    }

    void drawCaptureConfiguration(const Timer::ThreadInfo & /*info*/,
                                  const Snapshot * snapshot) {
        ImGui::Separator();
        ImGui::TextUnformatted("CAPTURE UPDATE");
        ImGui::Separator();

        // Common mode: either close a capture after N completed calls of a
        // concrete timer, or after a fixed duration. The timer selector is built
        // from actually observed timers whenever a completed snapshot exists.
        int mode = m_editor.window == Timer::WindowMode::TriggerCalls ? 0 : 1;
        ImGui::SetNextItemWidth(165.0f);
        if (ImGui::Combo("Update every", &mode, "N calls\0N milliseconds\0")) {
            m_editor.window = mode == 0
                                  ? Timer::WindowMode::TriggerCalls
                                  : Timer::WindowMode::Duration;
            if (m_editor.window == Timer::WindowMode::TriggerCalls)
                ensureTriggerTimerSelection(snapshot);
            m_editor_dirty = true;
        }

        if (m_editor.window == Timer::WindowMode::TriggerCalls) {
            const std::string previous_trigger = m_editor.trigger_timer;
            ensureTriggerTimerSelection(snapshot);
            if (m_editor.trigger_timer != previous_trigger) {
                m_editor_dirty = true;
                m_frame_root_path = m_editor.trigger_timer;
                m_frame_parent_path = m_frame_root_path;
            }

            ImGui::SameLine();
            if (drawObservedTimerSelector("Timer", snapshot, m_editor.trigger_timer, 270.0f)) {
                m_editor_dirty = true;
                m_frame_root_path = m_editor.trigger_timer;
                m_frame_parent_path = m_frame_root_path;
            }

            ImGui::SameLine();
            int calls = static_cast<int>(std::min<std::uint64_t>(
                m_editor.trigger_calls,
                static_cast<std::uint64_t>(std::numeric_limits<int>::max())));
            ImGui::SetNextItemWidth(90.0f);
            if (ImGui::InputInt("Calls", &calls)) {
                m_editor.trigger_calls = static_cast<std::uint64_t>(std::max(1, calls));
                m_editor_dirty = true;
            }
        }
        else {
            ImGui::SameLine();
            double duration = m_editor.duration_ms;
            ImGui::SetNextItemWidth(120.0f);
            if (ImGui::InputDouble("Milliseconds", &duration, 10.0, 100.0, "%.3f")) {
                m_editor.duration_ms = std::max(0.001, duration);
                m_editor_dirty = true;
            }
        }

        ImGui::SameLine();
        if (ImGui::Button("Restart now")) {
            Timer::restartCapture(m_selected_id);
            m_action_status = "Capture restarted";
        }

        ImGui::SameLine();
        if (ImGui::Button("Advanced..."))
            m_show_advanced = true;

        // Visible settings are always active.
        if (m_editor_dirty) {
            Timer::configureCapture(m_selected_id, m_editor, true);
            persistEditorParams();
            m_editor_dirty = false;
            m_action_status = "Capture settings applied";
        }
    }

    void drawCaptureStatus(const Timer::ThreadInfo & /*info*/) {
        const Timer::ThreadStatus status = Timer::getThreadStatus(m_selected_id);
        const CaptureConfig cfg = Timer::getCaptureConfig(m_selected_id);

        ImGui::Separator();
        ImGui::TextDisabled("ACTIVE:");
        ImGui::SameLine();
        if (cfg.scope == Timer::CaptureScope::TimerSubtree)
            ImGui::Text("%s subtree", cfg.scope_timer.empty() ? "<timer>" : cfg.scope_timer.c_str());
        else
            ImGui::Text("whole thread");
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        if (cfg.window == Timer::WindowMode::TriggerCalls) {
            const std::string boundary = cfg.trigger_timer.empty() ? std::string("top-level timer")
                                                                   : cfg.trigger_timer;
            ImGui::Text("%llu calls of %s",
                        static_cast<unsigned long long>(cfg.trigger_calls), boundary.c_str());
        }
        else {
            ImGui::Text("%.1f ms", cfg.duration_ms);
        }

        if (!status.recording_enabled) {
            ImGui::TextDisabled("Paused");
        }
        else if (cfg.window == Timer::WindowMode::TriggerCalls) {
            const std::string boundary = cfg.trigger_timer.empty() ? std::string("top-level timer")
                                                                   : cfg.trigger_timer;
            if (status.capture_started) {
                ImGui::Text("Capturing: %llu / %llu completed calls",
                            static_cast<unsigned long long>(status.trigger_calls),
                            static_cast<unsigned long long>(cfg.trigger_calls));
            }
            else {
                ImGui::TextDisabled("Waiting for the next %s call; that call becomes t = 0.",
                                    boundary.c_str());
            }
        }
        else {
            if (status.capture_started)
                ImGui::Text("Capturing: %.1f / %.1f ms", status.elapsed_ms, cfg.duration_ms);
            else
                ImGui::TextDisabled("Waiting for the next clean top-level boundary.");
        }

        ImGui::SameLine();
        ImGui::TextDisabled("| completed captures: %llu",
                            static_cast<unsigned long long>(status.completed_captures));

        if (cfg.window == Timer::WindowMode::TriggerCalls)
            ImGui::TextDisabled("N calls fixes the number of boundary calls; elapsed time is a result.");
        else
            ImGui::TextDisabled("Duration fixes elapsed time; the number of timer calls is a result.");
    }

    void initializeAnalysisDefaults(const Snapshot & snapshot) {
        if (m_distribution_root_path.empty())
            m_distribution_root_path = !m_selected_row_path.empty()
                                           ? m_selected_row_path
                                           : defaultAnalysisPath(snapshot);

        if (m_frame_root_path.empty())
            m_frame_root_path = defaultFrameRootPath(snapshot);

        if (m_frame_parent_path.empty())
            m_frame_parent_path = m_frame_root_path;

        if (m_timeline_root_path.empty())
            m_timeline_root_path = m_frame_root_path.empty()
                                       ? defaultAnalysisPath(snapshot)
                                       : m_frame_root_path;
    }

    void drawActionToolbar(const Snapshot & snapshot) {
        ImGui::Separator();

        if (ImGui::Button("Filters"))
            m_show_filters = true;
        ImGui::SameLine();
        if (ImGui::Button("Advanced capture"))
            m_show_advanced = true;
        ImGui::SameLine();
        if (ImGui::Button("Copy capture"))
            copyMarkdown(snapshot, std::string());
        ImGui::SameLine();
        if (ImGui::Button("Copy selected subtree") && !m_selected_row_path.empty())
            copyMarkdown(snapshot, m_selected_row_path);
        ImGui::SameLine();
        if (ImGui::Button("Set baseline")) {
            m_baseline = std::make_shared<const Snapshot>(snapshot);
            m_saved_runs.upsert(toComparisonRun(snapshot));
            m_action_status = "Baseline pinned to capture " +
                              std::to_string(snapshot.capture.index);
        }

        if (m_baseline) {
            ImGui::SameLine();
            ImGui::TextDisabled("Baseline #%llu",
                                static_cast<unsigned long long>(m_baseline->capture.index));
        }

        if (!m_selected_row_path.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("| selected: %s", m_selected_row_path.c_str());
        }

        if (!m_action_status.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("| %s", m_action_status.c_str());
        }
    }

    void drawMainTabs(const Snapshot & snapshot) {
        ImGui::Separator();
        if (!ImGui::BeginTabBar("ProfilerMainTabs"))
            return;

        if (ImGui::BeginTabItem("Table")) {
            drawMainTimerTable(snapshot);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Diagram")) {
            drawDiagramWindow(snapshot);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Frames")) {
            drawFramesTab(snapshot);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Timeline")) {
            drawTimelineTab(snapshot);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Values")) {
            drawValuesTab(snapshot);
            ImGui::EndTabItem();
        }

        // Original pinned-capture comparison plus the optional multi-run
        // comparison are accessible without obscuring timeline/diagram/table.
        if (ImGui::BeginTabItem("Compare")) {
            drawCaptureArchiveControls();
            if (ImGui::Button("Open side-by-side comparison window"))
                m_open_inspector=true;
            drawCompareTab(snapshot);
            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }

    void drawSummary(const Snapshot & snapshot) {
        ImGui::Separator();
        ImGui::TextUnformatted("CAPTURE SUMMARY");
        ImGui::Separator();

        if (ImGui::BeginTable("CaptureSummary", 7,
                              ImGuiTableFlags_BordersInnerV |
                                  ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Capture");
            ImGui::TableSetupColumn("Wall ms");
            ImGui::TableSetupColumn("Measured ms");
            ImGui::TableSetupColumn("Coverage %");
            ImGui::TableSetupColumn("Trigger calls");
            ImGui::TableSetupColumn("Trigger Hz");
            ImGui::TableSetupColumn("Timers / values");
            ImGui::TableHeadersRow();
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::Text("#%llu", static_cast<unsigned long long>(snapshot.capture.index));
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%.3f", snapshot.capture.wall_ms);
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%.3f", snapshot.capture.scope_ms);
            ImGui::TableSetColumnIndex(3);
            ImGui::Text("%.2f", snapshot.capture.coverage_percent);
            ImGui::TableSetColumnIndex(4);
            ImGui::Text("%llu", static_cast<unsigned long long>(snapshot.capture.trigger_calls));
            ImGui::TableSetColumnIndex(5);
            ImGui::Text("%.3f", snapshot.capture.trigger_hz);
            ImGui::TableSetColumnIndex(6);
            ImGui::Text("%zu / %zu", snapshot.timers.size(), snapshot.values.size());

            ImGui::EndTable();
        }

        ImGui::TextDisabled("%s | %s | %s",
                            Timer::formatWallTime(snapshot.capture.created_at).c_str(),
                            scopeName(snapshot.capture.config.scope),
                            windowName(snapshot.capture.config.window));
        if (!snapshot.capture.config.run_label.empty()) {
            ImGui::SameLine();
            ImGui::Text("| %s", snapshot.capture.config.run_label.c_str());
        }
        if (snapshot.capture.timeline_truncated) {
            ImGui::SameLine();
            ImGui::TextDisabled("| timeline truncated; statistics remain complete");
        }
    }

    void drawMainTimerTable(const Snapshot & snapshot) {
        ImGui::Separator();
        ImGui::TextUnformatted("TIMERS");
        ImGui::SameLine();
        ImGui::TextDisabled("Select a row to reuse it in Diagram/Timeline; analysis views are available in the tabs above.");
        ImGui::Separator();

        const ImGuiTableFlags flags =
            ImGuiTableFlags_Borders |
            ImGuiTableFlags_RowBg |
            ImGuiTableFlags_Resizable |
            ImGuiTableFlags_ScrollY |
            ImGuiTableFlags_SizingStretchProp;

        const float available_height = std::max(180.0f, ImGui::GetContentRegionAvail().y);
        if (!ImGui::BeginTable("ProfilerMainTimers", 11, flags, ImVec2(0.0f, available_height)))
            return;

        setupMainTimerColumns();
        ImGui::TableHeadersRow();

        for (const auto & timer : snapshot.timers) {
            if (timer.parent_path.empty())
                drawMainHierarchyRow(snapshot, timer, 0u);
        }
        ImGui::EndTable();
    }

    void setupMainTimerColumns() {
        ImGui::TableSetupColumn("Timer", ImGuiTableColumnFlags_WidthStretch, 2.7f);
        ImGui::TableSetupColumn("Calls", ImGuiTableColumnFlags_WidthFixed, 66.0f);
        ImGui::TableSetupColumn("Total ms", ImGuiTableColumnFlags_WidthFixed, 84.0f);
        ImGui::TableSetupColumn("Self ms", ImGuiTableColumnFlags_WidthFixed, 84.0f);
        ImGui::TableSetupColumn("Mean", ImGuiTableColumnFlags_WidthFixed, 76.0f);
        ImGui::TableSetupColumn("StdDev", ImGuiTableColumnFlags_WidthFixed, 76.0f);
        ImGui::TableSetupColumn("Min", ImGuiTableColumnFlags_WidthFixed, 70.0f);
        ImGui::TableSetupColumn("Max", ImGuiTableColumnFlags_WidthFixed, 70.0f);
        ImGui::TableSetupColumn("% parent", ImGuiTableColumnFlags_WidthFixed, 76.0f);
        ImGui::TableSetupColumn("% capture", ImGuiTableColumnFlags_WidthFixed, 78.0f);
        ImGui::TableSetupColumn("Hz", ImGuiTableColumnFlags_WidthFixed, 70.0f);
    }

    void drawMainHierarchyRow(const Snapshot & snapshot,
                              const TimerStats & timer,
                              unsigned display_depth) {
        const bool level_visible = static_cast<int>(timer.level) >= d_min_level.getValue() &&
                                   static_cast<int>(timer.level) <= d_max_level.getValue();
        const bool visible = isPathVisible(timer.path) && level_visible;
        const bool has_children = hasChildren(snapshot, timer.path);
        const bool expanded = branchExpanded(timer.path);

        if (visible)
            drawMainTimerRow(timer, has_children, expanded, display_depth);

        if (!has_children || !expanded)
            return;

        // A filtered parent must not leave an artificial empty indentation level.
        const unsigned child_depth = display_depth + (visible ? 1u : 0u);
        for (const auto & child : snapshot.timers) {
            if (child.parent_path == timer.path)
                drawMainHierarchyRow(snapshot, child, child_depth);
        }
    }

    void drawMainTimerRow(const TimerStats & timer,
                          bool has_children,
                          bool expanded,
                          unsigned display_depth) {
        ImGui::TableNextRow();
        ImGui::PushID(timer.path.c_str());

        const bool selected = m_selected_row_path == timer.path;
        if (selected)
            ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0,
                                   ImGui::GetColorU32(ImGuiCol_HeaderActive, 0.35f));

        ImGui::TableSetColumnIndex(0);
        const float indent = static_cast<float>(display_depth) * 10.0f;
        if (indent > 0.0f)
            ImGui::Indent(indent);

        // Reserve exactly one expander slot at every depth. Root is therefore
        // truly depth 0 and children move by one compact 10 px step only.
        if (has_children) {
            if (ImGui::ArrowButton("##expand", expanded ? ImGuiDir_Down : ImGuiDir_Right))
                m_branch_expanded[timer.path] = !expanded;
            ImGui::SameLine();
        }
        else {
            ImGui::Dummy(ImVec2(ImGui::GetFrameHeight(), 1.0f));
            ImGui::SameLine();
        }

        const std::string selectable = timer.label + "##select";
        if (ImGui::Selectable(selectable.c_str(), selected,
                              ImGuiSelectableFlags_SpanAllColumns |
                                  ImGuiSelectableFlags_AllowOverlap)) {
            m_selected_row_path = timer.path;
            d_selected_timer.setValue(timer.path);
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", timer.path.c_str());
        if (indent > 0.0f)
            ImGui::Unindent(indent);

        ImGui::TableSetColumnIndex(1); ImGui::Text("%llu", static_cast<unsigned long long>(timer.calls));
        ImGui::TableSetColumnIndex(2); ImGui::Text("%.3f", timer.total_ms);
        ImGui::TableSetColumnIndex(3); ImGui::Text("%.3f", timer.self_total_ms);
        ImGui::TableSetColumnIndex(4); ImGui::Text("%.4f", timer.mean_ms);
        ImGui::TableSetColumnIndex(5); ImGui::Text("%.4f", timer.stddev_ms);
        ImGui::TableSetColumnIndex(6); ImGui::Text("%.4f", timer.min_ms);
        ImGui::TableSetColumnIndex(7); ImGui::Text("%.4f", timer.max_ms);
        ImGui::TableSetColumnIndex(8); ImGui::Text("%.2f", timer.percent_parent);
        ImGui::TableSetColumnIndex(9); ImGui::Text("%.2f", timer.percent_scope);
        ImGui::TableSetColumnIndex(10); ImGui::Text("%.3f", timer.calls_per_second);

        ImGui::PopID();
    }

    void drawValuesTab(const Snapshot & snapshot) {
        ImGui::SetNextItemWidth(260.0f);
        ImGui::InputTextWithHint("##ValueFilter", "filter recorded values...",
                                 m_value_filter, sizeof(m_value_filter));

        const ImGuiTableFlags flags =
            ImGuiTableFlags_Borders |
            ImGuiTableFlags_RowBg |
            ImGuiTableFlags_Resizable |
            ImGuiTableFlags_ScrollY;

        if (!ImGui::BeginTable("ProfilerValues", 8, flags, ImVec2(0.0f, 460.0f)))
            return;

        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 2.5f);
        ImGui::TableSetupColumn("Samples");
        ImGui::TableSetupColumn("Last");
        ImGui::TableSetupColumn("Mean");
        ImGui::TableSetupColumn("StdDev");
        ImGui::TableSetupColumn("Min");
        ImGui::TableSetupColumn("Max");
        ImGui::TableSetupColumn("Hz");
        ImGui::TableHeadersRow();

        for (const auto & value : snapshot.values) {
            if (!filterMatches(value.path, m_value_filter))
                continue;
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(value.path.c_str());
            ImGui::TableSetColumnIndex(1); ImGui::Text("%llu", static_cast<unsigned long long>(value.samples));
            ImGui::TableSetColumnIndex(2); ImGui::Text("%.6g", value.last);
            ImGui::TableSetColumnIndex(3); ImGui::Text("%.6g", value.mean);
            ImGui::TableSetColumnIndex(4); ImGui::Text("%.6g", value.stddev);
            ImGui::TableSetColumnIndex(5); ImGui::Text("%.6g", value.min);
            ImGui::TableSetColumnIndex(6); ImGui::Text("%.6g", value.max);
            ImGui::TableSetColumnIndex(7); ImGui::Text("%.3f", value.samples_per_second);
        }

        ImGui::EndTable();
    }

    static double eventDuration(const TimelineRecord & event) {
        return std::max(0.0, event.end_ms - event.start_ms);
    }

    static const TimelineRecord * findEvent(const Snapshot & snapshot, std::uint64_t event_id) {
        if (event_id == 0)
            return nullptr;
        for (const auto & event : snapshot.timeline)
            if (event.event_id == event_id)
                return &event;
        return nullptr;
    }

    static bool eventInside(const Snapshot & snapshot,
                            const TimelineRecord & event,
                            std::uint64_t ancestor_id) {
        if (event.event_id == ancestor_id)
            return true;
        std::uint64_t parent = event.parent_event_id;
        std::size_t guard = 0;
        while (parent != 0 && guard++ <= snapshot.timeline.size()) {
            if (parent == ancestor_id)
                return true;
            const TimelineRecord * p = findEvent(snapshot, parent);
            if (!p)
                break;
            parent = p->parent_event_id;
        }
        return false;
    }

    static std::vector<const TimelineRecord *> concreteCalls(const Snapshot & snapshot,
                                                              const std::string & path) {
        std::vector<const TimelineRecord *> calls;
        for (const auto & event : snapshot.timeline)
            if (event.path == path)
                calls.push_back(&event);
        std::sort(calls.begin(), calls.end(), [](const TimelineRecord * a, const TimelineRecord * b) {
            if (a->start_ms != b->start_ms) return a->start_ms < b->start_ms;
            return a->event_id < b->event_id;
        });
        return calls;
    }

    static std::vector<const TimelineRecord *> concreteChildren(const Snapshot & snapshot,
                                                                 std::uint64_t parent_id) {
        std::vector<const TimelineRecord *> children;
        for (const auto & event : snapshot.timeline)
            if (event.parent_event_id == parent_id)
                children.push_back(&event);
        std::sort(children.begin(), children.end(), [](const TimelineRecord * a, const TimelineRecord * b) {
            if (a->start_ms != b->start_ms) return a->start_ms < b->start_ms;
            return a->event_id < b->event_id;
        });
        return children;
    }

    static double directChildrenTotal(const Snapshot & snapshot, std::uint64_t parent_id) {
        double total = 0.0;
        for (const auto & event : snapshot.timeline)
            if (event.parent_event_id == parent_id)
                total += eventDuration(event);
        return total;
    }

    void clampInspectedCall(std::size_t count) {
        if (count == 0) {
            m_inspect_call = 1;
            return;
        }
        m_inspect_call = std::max(1, std::min(m_inspect_call, static_cast<int>(count)));
    }

    void drawCallSelector(std::size_t count) {
        clampInspectedCall(count);
        ImGui::SetNextItemWidth(90.0f);
        if (ImGui::InputInt("Call", &m_inspect_call))
            clampInspectedCall(count);
        ImGui::SameLine();
        ImGui::TextDisabled("/ %zu", count);
        ImGui::SameLine();
        if (ImGui::SmallButton("<") && m_inspect_call > 1)
            --m_inspect_call;
        ImGui::SameLine();
        if (ImGui::SmallButton(">") && m_inspect_call < static_cast<int>(count))
            ++m_inspect_call;
    }

    static double timerDurationInsideFrame(const Snapshot & snapshot,
                                           const TimelineRecord & frame,
                                           const std::string & path) {
        if (frame.path == path)
            return eventDuration(frame);

        double total = 0.0;
        for (const auto & event : snapshot.timeline) {
            if (event.path == path && eventInside(snapshot, event, frame.event_id))
                total += eventDuration(event);
        }
        return total;
    }

    static std::uint64_t timerCallsInsideFrame(const Snapshot & snapshot,
                                               const TimelineRecord & frame,
                                               const std::string & path) {
        if (frame.path == path)
            return 1;

        std::uint64_t calls = 0;
        for (const auto & event : snapshot.timeline) {
            if (event.path == path && eventInside(snapshot, event, frame.event_id))
                ++calls;
        }
        return calls;
    }

    struct FramePlotCache {
        const Snapshot * snapshot = nullptr;
        std::uint64_t capture_index = 0;
        std::string root_path;
        std::vector<const TimelineRecord *> frames;
        std::vector<double> x;
        std::vector<double> zeros;
        std::vector<std::uint64_t> zero_calls;
        std::unordered_map<std::uint64_t, const TimelineRecord *> by_id;
        std::unordered_map<std::uint64_t, int> event_to_frame;
        std::unordered_map<std::string, std::vector<double>> durations;
        std::unordered_map<std::string, std::vector<std::uint64_t>> calls;

        void clear() {
            snapshot = nullptr;
            capture_index = 0;
            root_path.clear();
            frames.clear();
            x.clear();
            zeros.clear();
            zero_calls.clear();
            by_id.clear();
            event_to_frame.clear();
            durations.clear();
            calls.clear();
        }
    };

    void ensureFramePlotCache(const Snapshot & snapshot, const std::string & root_path) {
        if (m_frame_cache.snapshot == &snapshot &&
            m_frame_cache.capture_index == snapshot.capture.index &&
            m_frame_cache.root_path == root_path)
            return;

        m_frame_cache.clear();
        m_frame_cache.snapshot = &snapshot;
        m_frame_cache.capture_index = snapshot.capture.index;
        m_frame_cache.root_path = root_path;

        const std::size_t event_count = snapshot.timeline.size();
        m_frame_cache.by_id.reserve(event_count * 2 + 1);
        m_frame_cache.event_to_frame.reserve(event_count * 2 + 1);

        for (const auto & event : snapshot.timeline)
            m_frame_cache.by_id.emplace(event.event_id, &event);

        for (const auto & event : snapshot.timeline) {
            if (event.path == root_path)
                m_frame_cache.frames.push_back(&event);
        }
        std::sort(m_frame_cache.frames.begin(), m_frame_cache.frames.end(),
                  [](const TimelineRecord * a, const TimelineRecord * b) {
                      if (a->start_ms != b->start_ms) return a->start_ms < b->start_ms;
                      return a->event_id < b->event_id;
                  });

        const std::size_t frame_count = m_frame_cache.frames.size();
        m_frame_cache.x.resize(frame_count);
        m_frame_cache.zeros.assign(frame_count, 0.0);
        m_frame_cache.zero_calls.assign(frame_count, 0);
        for (std::size_t i = 0; i < frame_count; ++i) {
            m_frame_cache.x[i] = static_cast<double>(i + 1);
            m_frame_cache.event_to_frame[m_frame_cache.frames[i]->event_id] = static_cast<int>(i);
        }

        // Resolve each event to the selected frame-root ancestor exactly once.
        // The previous implementation rescanned the complete timeline for every
        // timer x every frame x every ImGui redraw. This memoized ancestry walk is
        // effectively O(number of retained events * tree depth) per new snapshot.
        auto resolve_frame = [this](const TimelineRecord & start_event) -> int {
            auto known = m_frame_cache.event_to_frame.find(start_event.event_id);
            if (known != m_frame_cache.event_to_frame.end())
                return known->second;

            std::vector<std::uint64_t> chain;
            chain.reserve(16);
            const TimelineRecord * current = &start_event;
            int frame_index = -1;
            std::size_t guard = 0;

            while (current && guard++ <= m_frame_cache.by_id.size()) {
                auto cached = m_frame_cache.event_to_frame.find(current->event_id);
                if (cached != m_frame_cache.event_to_frame.end()) {
                    frame_index = cached->second;
                    break;
                }

                chain.push_back(current->event_id);
                if (current->parent_event_id == 0)
                    break;

                auto parent = m_frame_cache.by_id.find(current->parent_event_id);
                current = parent == m_frame_cache.by_id.end() ? nullptr : parent->second;
            }

            for (std::uint64_t id : chain)
                m_frame_cache.event_to_frame[id] = frame_index;
            return frame_index;
        };

        for (const auto & event : snapshot.timeline) {
            const int frame_index = resolve_frame(event);
            if (frame_index < 0 || static_cast<std::size_t>(frame_index) >= frame_count)
                continue;

            auto & duration_series = m_frame_cache.durations[event.path];
            if (duration_series.empty())
                duration_series.assign(frame_count, 0.0);
            duration_series[static_cast<std::size_t>(frame_index)] += eventDuration(event);

            auto & call_series = m_frame_cache.calls[event.path];
            if (call_series.empty())
                call_series.assign(frame_count, 0);
            ++call_series[static_cast<std::size_t>(frame_index)];
        }
    }

    const std::vector<double> & frameDurationsCached(const std::string & path) const {
        auto found = m_frame_cache.durations.find(path);
        return found == m_frame_cache.durations.end() ? m_frame_cache.zeros : found->second;
    }

    const std::vector<std::uint64_t> & frameCallsCached(const std::string & path) const {
        auto found = m_frame_cache.calls.find(path);
        return found == m_frame_cache.calls.end() ? m_frame_cache.zero_calls : found->second;
    }

    void drawFramesTab(const Snapshot & snapshot) {
        if (snapshot.timeline.empty()) {
            ImGui::TextDisabled("No per-call data. Enable 'Keep per-call timeline' in Advanced capture settings.");
            return;
        }

        if (m_frame_root_path.empty())
            m_frame_root_path = defaultFrameRootPath(snapshot);
        ensureAnalysisPath(snapshot, m_frame_root_path);

        ImGui::TextUnformatted("Frame definition");
        if (drawObservedTimerSelector("Frame root", &snapshot, m_frame_root_path, 430.0f)) {
            m_frame_parent_path = m_frame_root_path;
            m_inspect_call = 1;
        }

        ensureFramePlotCache(snapshot, m_frame_root_path);
        const auto & frames = m_frame_cache.frames;
        if (frames.empty()) {
            ImGui::TextDisabled("No retained calls of %s in this capture.", m_frame_root_path.c_str());
            return;
        }

        const TimerStats * frame_root_stats = Timer::findTimer(snapshot, m_frame_root_path);
        const std::uint64_t aggregate_calls = frame_root_stats ? frame_root_stats->calls : 0;

        ImGui::SameLine();
        ImGui::TextDisabled("%zu concrete calls retained", frames.size());

        const bool root_is_trigger = timerMatchesSelector(snapshot, m_frame_root_path,
                                                          snapshot.capture.config.trigger_timer);
        if (snapshot.capture.config.window == Timer::WindowMode::TriggerCalls && root_is_trigger) {
            ImGui::Text("Capture target: %llu calls of %s | Frames available: %zu",
                        static_cast<unsigned long long>(snapshot.capture.config.trigger_calls),
                        snapshot.capture.config.trigger_timer.c_str(),
                        frames.size());
            if (frames.size() != static_cast<std::size_t>(snapshot.capture.config.trigger_calls)) {
                ImGui::TextDisabled("Expected %llu frame calls but retained %zu. Check timeline truncation or the selected path.",
                                    static_cast<unsigned long long>(snapshot.capture.config.trigger_calls),
                                    frames.size());
            }
        }
        else {
            ImGui::Text("Selected frame root was called %llu times in this capture (%zu concrete calls retained).",
                        static_cast<unsigned long long>(aggregate_calls), frames.size());
        }

        if (m_frame_parent_path.empty() ||
            !pathInside(m_frame_parent_path, m_frame_root_path) ||
            !Timer::findTimer(snapshot, m_frame_parent_path)) {
            m_frame_parent_path = m_frame_root_path;
        }

        ImGui::Separator();
        ImGui::TextUnformatted("Breakdown inside each frame");
        drawSubtreeTimerSelector("Parent", snapshot, m_frame_root_path,
                                 m_frame_parent_path, 430.0f);

        const TimerStats * parent = Timer::findTimer(snapshot, m_frame_parent_path);
        if (!parent)
            return;

        std::vector<const TimerStats *> children;
        for (const auto & timer : snapshot.timers) {
            if (timer.parent_path == parent->path && isPathVisible(timer.path))
                children.push_back(&timer);
        }
        std::sort(children.begin(), children.end(), [](const TimerStats * a, const TimerStats * b) {
            return a->total_ms > b->total_ms;
        });

        std::vector<const TimerStats *> curves;
        curves.push_back(parent);
        curves.insert(curves.end(), children.begin(), children.end());

        ImGui::TextDisabled("X = call index of the frame root. The parent and all of its direct visible children are plotted automatically.");
        if (children.empty())
            ImGui::TextDisabled("The selected parent has no direct visible children; only its own duration is shown.");

        const std::string plot_id = std::string("Per-frame duration###frames_") + m_frame_root_path;
        if (ImPlot::BeginPlot(plot_id.c_str(), ImVec2(-1.0f, 390.0f))) {
            ImPlot::SetupAxes("Frame call (0..N)", "Duration inside frame (ms)",
                              ImPlotAxisFlags_None, ImPlotAxisFlags_AutoFit);
            // With 100 calls the default visible domain is exactly 0..100.
            ImPlot::SetupAxisLimits(ImAxis_X1, 0.0,
                                    std::max(1.0, static_cast<double>(frames.size())),
                                    ImGuiCond_Once);
            ImPlot::SetupLegend(ImPlotLocation_NorthEast, ImPlotLegendFlags_None);

            for (const TimerStats * timer : curves) {
                const auto & y = frameDurationsCached(timer->path);

                std::string label;
                if (timer->path == parent->path)
                    label = std::string("[parent] ") + timer->label;
                else
                    label = std::string("  ") + timer->label;
                label += "###frame_curve_" + timer->path;
                ImPlot::PlotLine(label.c_str(), m_frame_cache.x.data(), y.data(),
                                 static_cast<int>(m_frame_cache.x.size()));
            }
            ImPlot::EndPlot();
        }

        drawCallSelector(frames.size());
        const TimelineRecord & selected_frame = *frames[static_cast<std::size_t>(m_inspect_call - 1)];
        ImGui::SameLine();
        ImGui::TextDisabled("selected frame #%d | duration %.4f ms | capture t=%.3f ms",
                            m_inspect_call, eventDuration(selected_frame), selected_frame.start_ms);

        ImGui::TextUnformatted("Displayed curves");
        if (ImGui::BeginTable("FrameAutomaticCurves", 8,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_Resizable |
                                  ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Timer", ImGuiTableColumnFlags_WidthStretch, 2.5f);
            ImGui::TableSetupColumn("Role");
            ImGui::TableSetupColumn("Calls");
            ImGui::TableSetupColumn("Calls/frame");
            ImGui::TableSetupColumn("Mean ms");
            ImGui::TableSetupColumn("StdDev");
            ImGui::TableSetupColumn("Min");
            ImGui::TableSetupColumn("Max");
            ImGui::TableHeadersRow();

            for (const TimerStats * timer : curves) {
                Timer::RunningMoments durations;
                std::uint64_t calls_inside_frames = 0;
                const auto & duration_series = frameDurationsCached(timer->path);
                const auto & call_series = frameCallsCached(timer->path);
                for (double duration : duration_series)
                    durations.add(duration);
                for (std::uint64_t calls : call_series)
                    calls_inside_frames += calls;

                ImGui::TableNextRow();
                ImGui::PushID(timer->path.c_str());

                ImGui::TableSetColumnIndex(0);
                const bool is_parent = timer->path == parent->path;
                if (!is_parent)
                    ImGui::Indent(12.0f);
                if (ImGui::Selectable(timer->label.c_str(), false,
                                      ImGuiSelectableFlags_SpanAllColumns)) {
                    // Clicking a direct child makes it the new parent and drills
                    // down one level, exactly like the Diagram tab.
                    m_frame_parent_path = timer->path;
                }
                if (!is_parent)
                    ImGui::Unindent(12.0f);

                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(is_parent ? "parent" : "child");
                ImGui::TableSetColumnIndex(2);
                ImGui::Text("%llu", static_cast<unsigned long long>(calls_inside_frames));
                ImGui::TableSetColumnIndex(3);
                ImGui::Text("%.3f", frames.empty()
                                         ? 0.0
                                         : static_cast<double>(calls_inside_frames) /
                                               static_cast<double>(frames.size()));
                ImGui::TableSetColumnIndex(4); ImGui::Text("%.6g", durations.mean);
                ImGui::TableSetColumnIndex(5); ImGui::Text("%.6g", durations.stddev());
                ImGui::TableSetColumnIndex(6); ImGui::Text("%.6g", durations.count ? durations.min : 0.0);
                ImGui::TableSetColumnIndex(7); ImGui::Text("%.6g", durations.count ? durations.max : 0.0);

                ImGui::PopID();
            }
            ImGui::EndTable();
        }

        ImGui::TextDisabled("Parent path: %s", parent->path.c_str());
    }

    // A timer path must always have the same color, including across captures
    // and when the user changes the inspected nesting level.
    static ImU32 timelineTaskColor(const std::string & path) {
        std::uint32_t hash = 2166136261u;
        for (unsigned char c : path) {
            hash ^= c;
            hash *= 16777619u;
        }
        const float hue = static_cast<float>(hash % 360u) / 360.0f;
        return ImColor::HSV(hue, 0.60f, 0.90f);
    }

    void drawTimelineTab(const Snapshot & snapshot) {
        if (snapshot.timeline.empty()) {
            ImGui::TextDisabled("No timeline data. Enable 'Keep per-call timeline' in Advanced capture settings.");
            return;
        }

        ensureAnalysisPath(snapshot, m_timeline_root_path);
        drawTimerPathSelector("Root timer", snapshot, m_timeline_root_path);
        if (m_timeline_root_path.empty())
            return;

        const auto calls = concreteCalls(snapshot, m_timeline_root_path);
        if (calls.empty()) {
            ImGui::TextDisabled("No concrete call of this timer was retained.");
            return;
        }

        drawCallSelector(calls.size());
        const TimelineRecord & root = *calls[static_cast<std::size_t>(m_inspect_call - 1)];
        const double root_duration = eventDuration(root);

        ImGui::Text("%s | call %d/%zu | %.4f ms | capture t=[%.3f, %.3f] ms",
                    root.path.c_str(), m_inspect_call, calls.size(), root_duration,
                    root.start_ms, root.end_ms);

        // The selected level is relative to the chosen call. Inspect all
        // recorded levels before applying visibility filters so the selector
        // retains intermediate, possibly empty, levels (e.g. levels 0..5).
        std::vector<const TimelineRecord *> events;
        unsigned max_relative_level = 0;
        for (const auto & event : snapshot.timeline) {
            if (!eventInside(snapshot, event, root.event_id) || event.level < root.level)
                continue;
            max_relative_level = std::max(max_relative_level, event.level - root.level);
            // Level zero is the selected call itself and must remain visible,
            // even when the generic timer-path filter hides this root path.
            if (event.event_id == root.event_id || isPathVisible(event.path))
                events.push_back(&event);
        }
        std::sort(events.begin(), events.end(), [](const TimelineRecord * a, const TimelineRecord * b) {
            if (a->start_ms != b->start_ms) return a->start_ms < b->start_ms;
            if (a->level != b->level) return a->level < b->level;
            return a->end_ms > b->end_ms;
        });

        const int max_level = static_cast<int>(std::min<unsigned>(
            max_relative_level, static_cast<unsigned>(std::numeric_limits<int>::max())));
        int level = std::max(0, std::min(d_timeline_level.getValue(), max_level));
        if (level != d_timeline_level.getValue())
            d_timeline_level.setValue(level);
        ImGui::SetNextItemWidth(220.0f);
        if (ImGui::SliderInt("Nesting level", &level, 0, max_level))
            d_timeline_level.setValue(level);
        ImGui::SameLine();
        ImGui::TextDisabled("(relative to the selected call; gaps are idle time)");

        std::vector<const TimelineRecord *> level_events;
        level_events.reserve(events.size());
        for (const TimelineRecord * event : events) {
            if (event->level - root.level == static_cast<unsigned>(level))
                level_events.push_back(event);
        }

        // Measure the union, not the sum, in case distinct events at the same
        // recorded level overlap. Empty intervals are intentionally left blank.
        double active_ms = 0.0;
        double covered_until = 0.0;
        for (const TimelineRecord * event : level_events) {
            const double from = std::max(0.0, event->start_ms - root.start_ms);
            const double until = std::min(root_duration, event->end_ms - root.start_ms);
            if (until > std::max(from, covered_until))
                active_ms += until - std::max(from, covered_until);
            covered_until = std::max(covered_until, until);
        }
        ImGui::Text("Level %d: %zu calls | %.4f ms active (%.1f%% of selected call)",
                    level, level_events.size(), active_ms,
                    root_duration > 0.0 ? 100.0 * active_ms / root_duration : 0.0);

        // Give every selected call its own initial axis range while preserving
        // ImPlot's interactive horizontal zoom and pan within that call.
        const std::string plot_id = "Task activity###timeline_" +
                                    std::to_string(snapshot.capture.index) + "_" +
                                    std::to_string(root.event_id) + "_" + root.path;
        if (ImPlot::BeginPlot(plot_id.c_str(), ImVec2(-1.0f, 170.0f),
                              ImPlotFlags_NoLegend)) {
            ImPlot::SetupAxes("Time from call start (ms)", nullptr,
                              ImPlotAxisFlags_None, ImPlotAxisFlags_NoDecorations);
            ImPlot::SetupAxisLimits(ImAxis_X1, 0.0, std::max(1e-9, root_duration),
                                    ImPlotCond_Once);
            ImPlot::SetupAxisLimits(ImAxis_Y1, 0.0, 1.0, ImPlotCond_Always);

            ImDrawList * draw_list = ImPlot::GetPlotDrawList();
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            const bool plot_hovered = ImPlot::IsPlotHovered();
            const TimelineRecord * hovered_event = nullptr;
            std::size_t drawn = 0;
            ImPlot::PushPlotClipRect();
            for (const TimelineRecord * event : level_events) {
                if (drawn >= m_timeline_draw_limit)
                    break;
                const double start_ms = std::max(0.0, event->start_ms - root.start_ms);
                const double end_ms = std::min(root_duration, event->end_ms - root.start_ms);
                if (end_ms <= start_ms)
                    continue;

                const ImVec2 start = ImPlot::PlotToPixels(start_ms, 0.18);
                const ImVec2 end = ImPlot::PlotToPixels(end_ms, 0.82);
                const ImVec2 top_left(std::min(start.x, end.x),
                                      std::min(start.y, end.y));
                const ImVec2 bottom_right(std::max(start.x + 1.0f, end.x),
                                          std::max(start.y, end.y));
                draw_list->AddRectFilled(top_left, bottom_right,
                                         timelineTaskColor(event->path), 2.0f);

                if (plot_hovered && mouse.x >= top_left.x && mouse.x <= bottom_right.x &&
                    mouse.y >= top_left.y && mouse.y <= bottom_right.y) {
                    hovered_event = event;
                    draw_list->AddRect(top_left, bottom_right,
                                       ImGui::GetColorU32(ImGuiCol_Text), 2.0f);
                }
                ++drawn;
            }
            ImPlot::PopPlotClipRect();

            if (hovered_event) {
                ImGui::BeginTooltip();
                ImGui::TextUnformatted(hovered_event->label.c_str());
                ImGui::TextDisabled("%s", hovered_event->path.c_str());
                ImGui::Separator();
                ImGui::Text("Start: %.4f ms", hovered_event->start_ms - root.start_ms);
                ImGui::Text("Duration: %.4f ms", eventDuration(*hovered_event));
                ImGui::Text("Self: %.4f ms", hovered_event->self_ms);
                ImGui::EndTooltip();
            }
            ImPlot::EndPlot();
        }

        if (level_events.empty())
            ImGui::TextDisabled("No active task at this level in the selected call.");
        else if (level_events.size() > m_timeline_draw_limit)
            ImGui::TextDisabled("Displaying at most %zu intervals; table includes all calls.",
                                m_timeline_draw_limit);
        ImGui::TextDisabled("Colors identify task paths. Empty time spans are idle at this level; hover a bar to identify its task.");

        // Keep the readable table aligned with the selected level. The time
        // order matches the plot, rather than silently mixing all depths.
        if (ImGui::BeginTable("TimelineEvents", 5,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable,
                              ImVec2(0.0f, 300.0f))) {
            ImGui::TableSetupColumn("Task", ImGuiTableColumnFlags_WidthStretch, 2.6f);
            ImGui::TableSetupColumn("Start ms");
            ImGui::TableSetupColumn("Duration ms");
            ImGui::TableSetupColumn("Self ms");
            ImGui::TableSetupColumn("% call");
            ImGui::TableHeadersRow();
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(level_events.size()));
            while (clipper.Step()) {
                for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                    const TimelineRecord & event = *level_events[static_cast<std::size_t>(i)];
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(event.label.c_str());
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("%s", event.path.c_str());
                    ImGui::TableSetColumnIndex(1); ImGui::Text("%.4f", event.start_ms - root.start_ms);
                    ImGui::TableSetColumnIndex(2); ImGui::Text("%.4f", eventDuration(event));
                    ImGui::TableSetColumnIndex(3); ImGui::Text("%.4f", event.self_ms);
                    ImGui::TableSetColumnIndex(4);
                    ImGui::Text("%.2f", root_duration > 0.0
                                             ? 100.0 * eventDuration(event) / root_duration
                                             : 0.0);
                }
            }
            ImGui::EndTable();
        }
    }

    void drawConcreteBreakdownRow(const Snapshot & snapshot,
                                  const TimelineRecord & event,
                                  const TimelineRecord & root) {
        const TimelineRecord * parent = findEvent(snapshot, event.parent_event_id);
        const double duration = eventDuration(event);
        const double parent_duration = parent ? eventDuration(*parent) : eventDuration(root);
        const double root_duration = eventDuration(root);

        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::Indent(static_cast<float>(event.level - root.level) * 14.0f);
        ImGui::TextUnformatted(event.label.c_str());
        ImGui::Unindent(static_cast<float>(event.level - root.level) * 14.0f);
        ImGui::TableSetColumnIndex(1); ImGui::Text("%.2f", event.event_id == root.event_id ? 100.0 : (parent_duration > 0.0 ? 100.0 * duration / parent_duration : 0.0));
        ImGui::TableSetColumnIndex(2); ImGui::Text("%.2f", root_duration > 0.0 ? 100.0 * duration / root_duration : 0.0);
        ImGui::TableSetColumnIndex(3); ImGui::Text("%.4f", duration);
        ImGui::TableSetColumnIndex(4); ImGui::Text("%.4f", event.self_ms);
        ImGui::TableSetColumnIndex(5); ImGui::Text("%.4f", event.start_ms - root.start_ms);

        for (const TimelineRecord * child : concreteChildren(snapshot, event.event_id))
            drawConcreteBreakdownRow(snapshot, *child, root);
    }

    void drawAggregateBreakdownRow(const Snapshot & snapshot,
                                   const TimerStats & timer,
                                   const TimerStats & root) {
        double parent_total = root.total_ms;
        if (!timer.parent_path.empty()) {
            if (const TimerStats * parent = Timer::findTimer(snapshot, timer.parent_path))
                parent_total = parent->total_ms;
        }

        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::Indent(static_cast<float>(timer.level - root.level) * 14.0f);
        ImGui::TextUnformatted(timer.label.c_str());
        ImGui::Unindent(static_cast<float>(timer.level - root.level) * 14.0f);
        ImGui::TableSetColumnIndex(1); ImGui::Text("%.2f", timer.path == root.path ? 100.0 : (parent_total > 0.0 ? 100.0 * timer.total_ms / parent_total : 0.0));
        ImGui::TableSetColumnIndex(2); ImGui::Text("%.2f", root.total_ms > 0.0 ? 100.0 * timer.total_ms / root.total_ms : 0.0);
        ImGui::TableSetColumnIndex(3); ImGui::Text("%.4f", timer.total_ms);
        ImGui::TableSetColumnIndex(4); ImGui::Text("%.4f", timer.self_total_ms);
        ImGui::TableSetColumnIndex(5); ImGui::Text("%llu", static_cast<unsigned long long>(timer.calls));
        ImGui::TableSetColumnIndex(6); ImGui::Text("%.4f", timer.mean_ms);

        for (const auto & child : snapshot.timers)
            if (child.parent_path == timer.path)
                drawAggregateBreakdownRow(snapshot, child, root);
    }

    void drawDistributionTab(const Snapshot & snapshot) {
        ensureAnalysisPath(snapshot, m_distribution_root_path);
        const TimerStats * aggregate_root = Timer::findTimer(snapshot, m_distribution_root_path);
        if (!aggregate_root) {
            ImGui::TextDisabled("No timer available for breakdown.");
            return;
        }

        drawTimerPathSelector("Root timer", snapshot, m_distribution_root_path);
        int mode = m_breakdown_per_call ? 0 : 1;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(180.0f);
        if (ImGui::Combo("View", &mode, "One concrete call\0Capture aggregate\0"))
            m_breakdown_per_call = mode == 0;

        if (m_breakdown_per_call) {
            const auto calls = concreteCalls(snapshot, m_distribution_root_path);
            if (calls.empty()) {
                ImGui::TextDisabled("No concrete calls retained for this timer.");
                return;
            }
            drawCallSelector(calls.size());
            const TimelineRecord & root = *calls[static_cast<std::size_t>(m_inspect_call - 1)];
            const double children = directChildrenTotal(snapshot, root.event_id);
            const double duration = eventDuration(root);
            const double budget = duration > 0.0 ? 100.0 * (children + root.self_ms) / duration : 0.0;

            ImGui::Text("Call %d/%zu | %.4f ms | direct children %.4f ms | self %.4f ms | budget %.2f%%",
                        m_inspect_call, calls.size(), duration, children, root.self_ms, budget);
            ImGui::TextDisabled("Each row is one actual invocation. %% parent is relative to its concrete parent in this call.");

            if (ImGui::BeginTable("ConcreteBreakdown", 6,
                                  ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                      ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY,
                                  ImVec2(0.0f, 520.0f))) {
                ImGui::TableSetupColumn("Call tree", ImGuiTableColumnFlags_WidthStretch, 2.8f);
                ImGui::TableSetupColumn("% parent");
                ImGui::TableSetupColumn("% root");
                ImGui::TableSetupColumn("Duration ms");
                ImGui::TableSetupColumn("Self ms");
                ImGui::TableSetupColumn("Start ms");
                ImGui::TableHeadersRow();
                drawConcreteBreakdownRow(snapshot, root, root);
                ImGui::EndTable();
            }
        }
        else {
            double direct_children = 0.0;
            for (const auto & timer : snapshot.timers)
                if (timer.parent_path == aggregate_root->path)
                    direct_children += timer.total_ms;
            const double budget = aggregate_root->total_ms > 0.0
                                      ? 100.0 * (direct_children + aggregate_root->self_total_ms) /
                                            aggregate_root->total_ms
                                      : 0.0;
            ImGui::Text("%s | %.4f ms over %llu calls | direct children + self = %.2f%%",
                        aggregate_root->path.c_str(), aggregate_root->total_ms,
                        static_cast<unsigned long long>(aggregate_root->calls), budget);
            ImGui::TextDisabled("Aggregated rows combine the same timer path across every call in this capture.");

            if (ImGui::BeginTable("AggregateBreakdown", 7,
                                  ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                      ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY,
                                  ImVec2(0.0f, 520.0f))) {
                ImGui::TableSetupColumn("Timer tree", ImGuiTableColumnFlags_WidthStretch, 2.8f);
                ImGui::TableSetupColumn("% parent");
                ImGui::TableSetupColumn("% root");
                ImGui::TableSetupColumn("Total ms");
                ImGui::TableSetupColumn("Self ms");
                ImGui::TableSetupColumn("Calls");
                ImGui::TableSetupColumn("Mean ms");
                ImGui::TableHeadersRow();
                drawAggregateBreakdownRow(snapshot, *aggregate_root, *aggregate_root);
                ImGui::EndTable();
            }
        }
    }

    // The existing single-capture comparison below remains intact. The run
    // model is also used by Assist Test and can ingest its CSV without a
    // simulation thread, solver singleton or shared-memory connection.
    static profiling::Run toComparisonRun(const Snapshot & snapshot) {
        profiling::Run run;
        run.id="advanced-timer/"+snapshot.capture.thread_name+"/"+
               std::to_string(snapshot.capture.index);
        run.label=snapshot.capture.config.run_label.empty()
            ? ("Capture #"+std::to_string(snapshot.capture.index)+" / "+
               snapshot.capture.thread_name)
            : (snapshot.capture.config.run_label+" / capture #"+
               std::to_string(snapshot.capture.index));
        run.source="AdvancedTimer";
        profiling::addMetric(run,"wall_ms",snapshot.capture.wall_ms,"ms");
        profiling::addMetric(run,"scope_ms",snapshot.capture.scope_ms,"ms");
        profiling::addMetric(run,"coverage_percent",snapshot.capture.coverage_percent,"%");
        profiling::addMetric(run,"trigger_calls",
            static_cast<double>(snapshot.capture.trigger_calls));
        profiling::addMetric(run,"trigger_hz",snapshot.capture.trigger_hz,"Hz");
        for(const auto& timer:snapshot.timers) {
            profiling::addMetric(run,"timer/"+timer.path+"/inclusive_ms",timer.total_ms,"ms");
            profiling::addMetric(run,"timer/"+timer.path+"/self_ms",timer.self_total_ms,"ms");
            profiling::addMetric(run,"timer/"+timer.path+"/mean_ms",timer.mean_ms,"ms");
            profiling::addMetric(run,"timer/"+timer.path+"/calls",
                static_cast<double>(timer.calls));
        }
        for(const auto& value:snapshot.values) {
            profiling::addMetric(run,"value/"+value.path+"/last",value.last);
            profiling::addMetric(run,"value/"+value.path+"/mean",value.mean);
        }
        for(const auto& event:snapshot.timeline)
            profiling::addSample(run,"timer/"+event.path+"/duration_ms",
                event.start_ms,std::max(0.0,event.end_ms-event.start_ms));
        return run;
    }

    // Import and comparison remain accessible even before a live timer has
    // produced a first capture; this is what makes ShowStats a reusable offline
    // analysis frontend as well as an in-simulation profiler.
    void drawStoredRunComparison() {
        ImGui::SetNextItemWidth(360.0f);
        ImGui::InputText("Solver metrics CSV",m_compare_import_file,
                         sizeof(m_compare_import_file));
        ImGui::SameLine();
        if(ImGui::Button("Import benchmark runs")) {
            try {
                const auto count=m_saved_runs.importSolverBundle(m_compare_import_file);
                m_action_status="Imported "+std::to_string(count)+" benchmark runs";
                m_compare_candidate=static_cast<int>(m_saved_runs.runs().size())-1;
            } catch(const std::exception& e) {
                m_action_status=e.what();
            }
        }
        profiling::drawComparison(m_saved_runs,m_compare_baseline,
                                  m_compare_candidate,&m_action_status);
        if(!m_action_status.empty())ImGui::TextWrapped("%s",m_action_status.c_str());
    }

    void drawCompareTab(const Snapshot & current) {
        if(ImGui::Button("Keep current capture as run")) {
            m_saved_runs.upsert(toComparisonRun(current));
            m_action_status="Saved capture for multi-run comparison";
            m_compare_candidate=static_cast<int>(m_saved_runs.runs().size())-1;
        }
        ImGui::Separator();
        drawStoredRunComparison();
        ImGui::Separator();
        ImGui::TextDisabled("Legacy pinned-capture timer comparison:");
        if (!m_baseline) {
            ImGui::TextDisabled("Pin a capture with 'Set as baseline' to compare optimization runs.");
            return;
        }

        ImGui::Text("Baseline #%llu (%s)  ->  Current #%llu (%s)",
                    static_cast<unsigned long long>(m_baseline->capture.index),
                    m_baseline->capture.config.run_label.c_str(),
                    static_cast<unsigned long long>(current.capture.index),
                    current.capture.config.run_label.c_str());

        if (ImGui::BeginTable("CompareSummary", 5,
                              ImGuiTableFlags_Borders |
                                  ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("Metric");
            ImGui::TableSetupColumn("Baseline");
            ImGui::TableSetupColumn("Current");
            ImGui::TableSetupColumn("Delta");
            ImGui::TableSetupColumn("Delta %");
            ImGui::TableHeadersRow();
            compareSummaryRow("Wall ms", m_baseline->capture.wall_ms, current.capture.wall_ms);
            compareSummaryRow("Measured scope ms", m_baseline->capture.scope_ms, current.capture.scope_ms);
            compareSummaryRow("Trigger Hz", m_baseline->capture.trigger_hz, current.capture.trigger_hz);
            ImGui::EndTable();
        }

        struct CompareRow {
            std::string path;
            const TimerStats * before = nullptr;
            const TimerStats * after = nullptr;
            double abs_self_delta = 0.0;
        };

        std::map<std::string, CompareRow> rows;
        for (const auto & timer : m_baseline->timers) {
            auto & row = rows[timer.path];
            row.path = timer.path;
            row.before = &timer;
        }
        for (const auto & timer : current.timers) {
            auto & row = rows[timer.path];
            row.path = timer.path;
            row.after = &timer;
        }

        std::vector<CompareRow *> ordered;
        ordered.reserve(rows.size());
        for (auto & item : rows) {
            CompareRow & row = item.second;
            const double before = row.before ? row.before->self_total_ms : 0.0;
            const double after = row.after ? row.after->self_total_ms : 0.0;
            row.abs_self_delta = std::abs(after - before);
            ordered.push_back(&row);
        }
        std::sort(ordered.begin(), ordered.end(), [](const CompareRow * a, const CompareRow * b) {
            return a->abs_self_delta > b->abs_self_delta;
        });

        const ImGuiTableFlags flags =
            ImGuiTableFlags_Borders |
            ImGuiTableFlags_RowBg |
            ImGuiTableFlags_Resizable |
            ImGuiTableFlags_ScrollY;
        if (!ImGui::BeginTable("CompareTimers", 10, flags, ImVec2(0.0f, 420.0f)))
            return;

        ImGui::TableSetupColumn("Timer", ImGuiTableColumnFlags_WidthStretch, 2.4f);
        ImGui::TableSetupColumn("Self before");
        ImGui::TableSetupColumn("Self now");
        ImGui::TableSetupColumn("Self delta");
        ImGui::TableSetupColumn("Self delta %");
        ImGui::TableSetupColumn("Total before");
        ImGui::TableSetupColumn("Total now");
        ImGui::TableSetupColumn("Mean before");
        ImGui::TableSetupColumn("Mean now");
        ImGui::TableSetupColumn("Calls now");
        ImGui::TableHeadersRow();

        for (const CompareRow * row : ordered) {
            const TimerStats zero{};
            const TimerStats & before = row->before ? *row->before : zero;
            const TimerStats & after = row->after ? *row->after : zero;

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(row->path.c_str());
            ImGui::TableSetColumnIndex(1); ImGui::Text("%.4f", before.self_total_ms);
            ImGui::TableSetColumnIndex(2); ImGui::Text("%.4f", after.self_total_ms);
            ImGui::TableSetColumnIndex(3); ImGui::Text("%+.4f", after.self_total_ms - before.self_total_ms);
            ImGui::TableSetColumnIndex(4); drawPercentDelta(before.self_total_ms, after.self_total_ms);
            ImGui::TableSetColumnIndex(5); ImGui::Text("%.4f", before.total_ms);
            ImGui::TableSetColumnIndex(6); ImGui::Text("%.4f", after.total_ms);
            ImGui::TableSetColumnIndex(7); ImGui::Text("%.5f", before.mean_ms);
            ImGui::TableSetColumnIndex(8); ImGui::Text("%.5f", after.mean_ms);
            ImGui::TableSetColumnIndex(9); ImGui::Text("%llu", static_cast<unsigned long long>(after.calls));
        }

        ImGui::EndTable();
    }

    void compareSummaryRow(const char * name, double before, double after) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(name);
        ImGui::TableSetColumnIndex(1); ImGui::Text("%.6g", before);
        ImGui::TableSetColumnIndex(2); ImGui::Text("%.6g", after);
        ImGui::TableSetColumnIndex(3); ImGui::Text("%+.6g", after - before);
        ImGui::TableSetColumnIndex(4); drawPercentDelta(before, after);
    }

    static void drawPercentDelta(double before, double after) {
        if (std::abs(before) <= std::numeric_limits<double>::epsilon()) {
            ImGui::TextDisabled("n/a");
            return;
        }
        ImGui::Text("%+.2f", 100.0 * (after - before) / before);
    }

    void drawAuxiliaryWindows(const Snapshot * snapshot) {
        if (m_show_advanced) {
            if (ImGui::Begin("Profiler - Advanced capture", &m_show_advanced))
                drawAdvancedCaptureWindow();
            ImGui::End();
        }

        if (m_show_filters && snapshot) {
            if (ImGui::Begin("Profiler - Filters", &m_show_filters))
                drawFiltersWindow(*snapshot);
            ImGui::End();
        }
    }

    void drawAdvancedCaptureWindow() {
        const Timer::ThreadStatus status = Timer::getThreadStatus(m_selected_id);

        bool recording = status.recording_enabled;
        if (ImGui::Checkbox("Record selected thread", &recording)) {
            Timer::setThreadCaptureEnabled(m_selected_id, recording);
            d_update.setValue(recording);
        }

        int scope = m_editor.scope == Timer::CaptureScope::WholeThread ? 0 : 1;
        ImGui::SetNextItemWidth(180.0f);
        if (ImGui::Combo("Measured scope", &scope, "Whole thread\0Timer subtree\0")) {
            m_editor.scope = scope == 0
                                 ? Timer::CaptureScope::WholeThread
                                 : Timer::CaptureScope::TimerSubtree;
            m_editor_dirty = true;
        }
        if (m_editor.scope == Timer::CaptureScope::TimerSubtree) {
            if (inputString("Scope timer", m_editor.scope_timer, 340.0f))
                m_editor_dirty = true;
        }

        if (inputString("Run note (optional)", m_editor.run_label, 360.0f))
            m_editor_dirty = true;

        int history_capacity = static_cast<int>(m_editor.history_capacity);
        ImGui::SetNextItemWidth(100.0f);
        if (ImGui::InputInt("Keep captures", &history_capacity)) {
            m_editor.history_capacity = static_cast<unsigned>(std::max(1, history_capacity));
            m_editor_dirty = true;
        }

        bool keep_timeline = m_editor.keep_timeline;
        if (ImGui::Checkbox("Keep per-call events", &keep_timeline)) {
            m_editor.keep_timeline = keep_timeline;
            m_editor_dirty = true;
        }
        if (m_editor.keep_timeline) {
            int max_records = static_cast<int>(std::min<std::size_t>(
                m_editor.max_timeline_records,
                static_cast<std::size_t>(std::numeric_limits<int>::max())));
            ImGui::SetNextItemWidth(120.0f);
            if (ImGui::InputInt("Max events", &max_records)) {
                m_editor.max_timeline_records = static_cast<std::size_t>(std::max(1, max_records));
                m_editor_dirty = true;
            }
        }

        char export_path[512];
        std::snprintf(export_path, sizeof(export_path), "%s", d_export_file.getValue().c_str());
        ImGui::SetNextItemWidth(360.0f);
        if (ImGui::InputText("Markdown notebook", export_path, sizeof(export_path)))
            d_export_file.setValue(export_path);

        if (const SnapshotPtr latest = Timer::getLatestSnapshot(m_selected_id)) {
            if (ImGui::Button("Append current capture to Markdown")) {
                std::string error;
                if (Timer::appendMarkdownReport(d_export_file.getValue(), *latest, &error))
                    m_action_status = "Appended run to " + d_export_file.getValue();
                else
                    m_action_status = error;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Clear retained captures")) {
            Timer::clearSnapshotHistory(m_selected_id);
            m_action_status = "Retained captures cleared";
        }

        if (m_editor_dirty) {
            Timer::configureCapture(m_selected_id, m_editor, true);
            persistEditorParams();
            m_editor_dirty = false;
        }
    }

    void drawFiltersWindow(const Snapshot & snapshot) {
        if (ImGui::Button("Show all"))
            m_visibility_overrides.clear();
        ImGui::SameLine();
        if (ImGui::Button("Hide selected subtree") && !m_selected_row_path.empty())
            setPathVisible(m_selected_row_path, false);
        ImGui::SameLine();
        if (ImGui::Button("Show selected subtree") && !m_selected_row_path.empty())
            setPathVisible(m_selected_row_path, true);

        int min_level = d_min_level.getValue();
        ImGui::SetNextItemWidth(80.0f);
        if (ImGui::InputInt("Min level", &min_level))
            d_min_level.setValue(std::max(0, min_level));
        ImGui::SameLine();
        int max_level = d_max_level.getValue();
        ImGui::SetNextItemWidth(80.0f);
        if (ImGui::InputInt("Max level", &max_level))
            d_max_level.setValue(std::max(d_min_level.getValue(), max_level));

        ImGui::SetNextItemWidth(300.0f);
        ImGui::InputTextWithHint("##FilterListSearch", "search timer path...",
                                 m_filter_window_text, sizeof(m_filter_window_text));

        if (ImGui::BeginTable("ProfilerFilterTable", 3,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable,
                              ImVec2(0.0f, 460.0f))) {
            ImGui::TableSetupColumn("Visible", ImGuiTableColumnFlags_WidthFixed, 65.0f);
            ImGui::TableSetupColumn("Timer", ImGuiTableColumnFlags_WidthStretch, 2.8f);
            ImGui::TableSetupColumn("Level", ImGuiTableColumnFlags_WidthFixed, 60.0f);
            ImGui::TableHeadersRow();
            for (const auto & timer : snapshot.timers) {
                if (!filterMatches(timer.path, m_filter_window_text))
                    continue;
                ImGui::TableNextRow();
                ImGui::PushID(timer.path.c_str());
                ImGui::TableSetColumnIndex(0);
                bool visible = isPathVisible(timer.path);
                if (ImGui::Checkbox("##visible", &visible))
                    setPathVisible(timer.path, visible);
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(timer.path.c_str());
                ImGui::TableSetColumnIndex(2);
                ImGui::Text("%u", timer.level);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }

    void drawDiagramWindow(const Snapshot & snapshot) {
        ensureAnalysisPath(snapshot, m_distribution_root_path);

        ImGui::TextUnformatted("Parent timer");
        drawTimerPathSelector("Parent", snapshot, m_distribution_root_path);
        if (!m_selected_row_path.empty()) {
            ImGui::SameLine();
            if (ImGui::SmallButton("Use table selection"))
                m_distribution_root_path = m_selected_row_path;
        }

        const TimerStats * root = Timer::findTimer(snapshot, m_distribution_root_path);
        if (!root) {
            ImGui::TextDisabled("No timer selected.");
            return;
        }

        drawDistributionBreadcrumb(snapshot, *root);

        std::vector<const TimerStats *> children;
        double visible_children_total = 0.0;
        double hidden_children_total = 0.0;
        for (const auto & timer : snapshot.timers) {
            if (timer.parent_path != root->path)
                continue;
            if (isPathVisible(timer.path)) {
                children.push_back(&timer);
                visible_children_total += timer.total_ms;
            }
            else {
                hidden_children_total += timer.total_ms;
            }
        }
        std::sort(children.begin(), children.end(), [](const TimerStats * a, const TimerStats * b) {
            return a->total_ms > b->total_ms;
        });

        const double root_total = std::max(0.0, root->total_ms);
        double self_total = std::max(0.0, root->self_total_ms);
        const double accounted = visible_children_total + hidden_children_total + self_total;
        const double residual = std::max(0.0, root_total - accounted);

        ImGui::Text("%s | total %.4f ms | calls %llu | mean %.4f ms",
                    root->path.c_str(), root_total,
                    static_cast<unsigned long long>(root->calls), root->mean_ms);
        ImGui::TextDisabled("Pie = direct children of this node + self time. Percentages are relative to this parent only.");

        std::vector<std::string> label_storage;
        std::vector<const char *> labels;
        std::vector<double> values;
        const auto as_percent = [root_total](double value) {
            return root_total > 0.0 ? 100.0 * value / root_total : 0.0;
        };
        for (const TimerStats * child : children) {
            label_storage.push_back(child->label + "###diagram_" + child->path);
            values.push_back(as_percent(child->total_ms));
        }
        if (self_total > 0.0) {
            label_storage.push_back("<self>");
            values.push_back(as_percent(self_total));
        }
        if (hidden_children_total > 0.0) {
            label_storage.push_back("<filtered>");
            values.push_back(as_percent(hidden_children_total));
        }
        if (residual > 1e-9) {
            label_storage.push_back("<unaccounted>");
            values.push_back(as_percent(residual));
        }
        labels.reserve(label_storage.size());
        for (const auto & label : label_storage)
            labels.push_back(label.c_str());

        if (!values.empty() && ImPlot::BeginPlot("Direct children distribution",
                                                 ImVec2(-1.0f, 340.0f),
                                                 ImPlotFlags_Equal)) {
            ImPlot::SetupLegend(ImPlotLocation_NorthEast, ImPlotLegendFlags_None);
            ImPlot::PlotPieChart(labels.data(), values.data(), static_cast<int>(values.size()),
                                 0.5, 0.5, 0.44, "%.1f%%", 90.0);
            ImPlot::EndPlot();
        }

        if (ImGui::BeginTable("DiagramChildren", 5,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_Resizable)) {
            ImGui::TableSetupColumn("Child", ImGuiTableColumnFlags_WidthStretch, 2.4f);
            ImGui::TableSetupColumn("% parent");
            ImGui::TableSetupColumn("Total ms");
            ImGui::TableSetupColumn("Self ms");
            ImGui::TableSetupColumn("Calls");
            ImGui::TableHeadersRow();
            for (const TimerStats * child : children) {
                ImGui::TableNextRow();
                ImGui::PushID(child->path.c_str());
                ImGui::TableSetColumnIndex(0);
                if (ImGui::Selectable(child->label.c_str(), false,
                                      ImGuiSelectableFlags_SpanAllColumns))
                    m_distribution_root_path = child->path;
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%.2f", root_total > 0.0 ? 100.0 * child->total_ms / root_total : 0.0);
                ImGui::TableSetColumnIndex(2); ImGui::Text("%.4f", child->total_ms);
                ImGui::TableSetColumnIndex(3); ImGui::Text("%.4f", child->self_total_ms);
                ImGui::TableSetColumnIndex(4); ImGui::Text("%llu", static_cast<unsigned long long>(child->calls));
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::TextDisabled("Select a child in the table to drill down; use the breadcrumb above to go back up.");
    }

    void handleCopyShortcut(const Snapshot & snapshot) {
        ImGuiIO & io = ImGui::GetIO();
        if (!io.KeyCtrl || io.WantTextInput)
            return;
        if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
            return;
        if (!ImGui::IsKeyPressed(ImGuiKey_C, false))
            return;

        copyMarkdown(snapshot, m_selected_row_path);
    }

    void copyMarkdown(const Snapshot & snapshot, const std::string & root) {
        const std::string text = Timer::snapshotToMarkdown(snapshot, root);
        ImGui::SetClipboardText(text.c_str());
        m_action_status = root.empty()
                              ? "Capture copied to clipboard"
                              : "Selected subtree copied to clipboard";
    }

    static const Timer::ThreadInfo * findThreadInfo(
        const std::vector<Timer::ThreadInfo> & threads,
        const std::thread::id & id) {
        for (const auto & info : threads) {
            if (info.id == id)
                return &info;
        }
        return nullptr;
    }

    static bool filterMatches(const std::string & text, const char * filter) {
        if (!filter || !*filter)
            return true;

        std::string haystack = text;
        std::string needle = filter;
        std::transform(haystack.begin(), haystack.end(), haystack.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        std::transform(needle.begin(), needle.end(), needle.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return haystack.find(needle) != std::string::npos;
    }

    static bool inputString(const char * label, std::string & value, float width) {
        char buffer[512];
        std::snprintf(buffer, sizeof(buffer), "%s", value.c_str());
        ImGui::SetNextItemWidth(width);
        if (!ImGui::InputText(label, buffer, sizeof(buffer)))
            return false;
        value = buffer;
        return true;
    }

    static bool pathInside(const std::string & path, const std::string & root) {
        if (root.empty())
            return true;
        if (path == root)
            return true;
        return path.size() > root.size() &&
               path.compare(0, root.size(), root) == 0 &&
               path[root.size()] == '/';
    }

    std::string defaultAnalysisPath(const Snapshot & snapshot) const {
        const std::string & requested = snapshot.capture.config.scope_timer;
        if (!requested.empty()) {
            for (const auto & timer : snapshot.timers)
                if (timer.path == requested)
                    return timer.path;
            for (const auto & timer : snapshot.timers)
                if (timer.label == requested)
                    return timer.path;
        }

        // Sofa is the most useful default for the ASSIST/SOFA bridge when it is
        // present, even in a whole-thread capture.
        for (const auto & timer : snapshot.timers)
            if (timer.label == "Sofa" && timer.parent_path.empty())
                return timer.path;

        for (const auto & timer : snapshot.timers)
            if (timer.parent_path.empty())
                return timer.path;

        return snapshot.timers.empty() ? std::string() : snapshot.timers.front().path;
    }

    void ensureAnalysisPath(const Snapshot & snapshot, std::string & path) const {
        if (!path.empty() && Timer::findTimer(snapshot, path))
            return;
        path = defaultAnalysisPath(snapshot);
    }

    static const TimerStats * findTimerBySelector(const Snapshot & snapshot,
                                                  const std::string & selector) {
        if (selector.empty())
            return nullptr;
        if (const TimerStats * exact = Timer::findTimer(snapshot, selector))
            return exact;
        for (const auto & timer : snapshot.timers) {
            if (timer.label == selector)
                return &timer;
        }
        return nullptr;
    }

    static bool timerMatchesSelector(const Snapshot & snapshot,
                                     const std::string & path,
                                     const std::string & selector) {
        const TimerStats * timer = Timer::findTimer(snapshot, path);
        if (!timer)
            return false;
        return timer->path == selector || timer->label == selector;
    }

    std::string defaultFrameRootPath(const Snapshot & snapshot) const {
        if (snapshot.capture.config.window == Timer::WindowMode::TriggerCalls) {
            if (const TimerStats * trigger =
                    findTimerBySelector(snapshot, snapshot.capture.config.trigger_timer))
                return trigger->path;
        }
        return defaultAnalysisPath(snapshot);
    }

    void ensureTriggerTimerSelection(const Snapshot * snapshot) {
        // A manually entered selector is intentional even if that timer has not
        // been observed yet. This is important for slow/conditional components:
        // users must be able to request "100 calls of Sofa" before Sofa starts.
        if (!m_editor.trigger_timer.empty())
            return;

        if (!snapshot || snapshot->timers.empty()) {
            m_editor.trigger_timer = "Sofa";
            return;
        }

        for (const auto & timer : snapshot->timers) {
            if (timer.label == "Sofa") {
                m_editor.trigger_timer = timer.path;
                return;
            }
        }

        for (const auto & timer : snapshot->timers) {
            if (timer.parent_path.empty()) {
                m_editor.trigger_timer = timer.path;
                return;
            }
        }

        m_editor.trigger_timer = snapshot->timers.front().path;
    }

    static bool drawObservedTimerSelector(const char * label,
                                          const Snapshot * snapshot,
                                          std::string & path,
                                          float width) {
        // Editable combo: free text is always accepted, while the popup is only
        // a convenience list populated from timers that have already been seen.
        // Never replace a non-empty typed value merely because it is not yet in
        // the latest snapshot.
        bool changed = false;
        ImGui::PushID(label);

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine();

        char buffer[512];
        std::snprintf(buffer, sizeof(buffer), "%s", path.c_str());
        ImGui::SetNextItemWidth(std::max(80.0f, width - 32.0f));
        const bool text_edited = ImGui::InputText("##timer_edit", buffer, sizeof(buffer));
        if (text_edited)
            path = buffer;
        // Do not restart a capture on every keystroke. Commit the edited timer
        // when the field loses focus (or when the user confirms the edit).
        if (ImGui::IsItemDeactivatedAfterEdit())
            changed = true;

        ImGui::SameLine();
        if (ImGui::SmallButton("v##observed_timer_picker"))
            ImGui::OpenPopup("##observed_timer_popup");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Choose an observed timer. The text field remains editable for timers not running yet.");

        if (ImGui::BeginPopup("##observed_timer_popup")) {
            if (!snapshot || snapshot->timers.empty()) {
                ImGui::TextDisabled("No timer observed yet. Type a timer label/path manually.");
            }
            else {
                for (const auto & timer : snapshot->timers) {
                    const bool is_selected = timer.path == path || timer.label == path;
                    const std::string entry =
                        timer.path + "  [" + std::to_string(timer.calls) + " calls]##observed_" + timer.path;
                    if (ImGui::Selectable(entry.c_str(), is_selected)) {
                        path = timer.path;
                        changed = true;
                        ImGui::CloseCurrentPopup();
                    }
                    if (is_selected)
                        ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndPopup();
        }

        ImGui::PopID();
        return changed;
    }

    static bool drawSubtreeTimerSelector(const char * label,
                                         const Snapshot & snapshot,
                                         const std::string & root,
                                         std::string & path,
                                         float width) {
        const TimerStats * selected = Timer::findTimer(snapshot, path);
        const char * preview = selected ? selected->path.c_str() : "<timer>";
        bool changed = false;

        ImGui::SetNextItemWidth(width);
        if (ImGui::BeginCombo(label, preview)) {
            for (const auto & timer : snapshot.timers) {
                if (!pathInside(timer.path, root))
                    continue;
                const bool is_selected = timer.path == path;
                const std::string entry =
                    timer.path + "  [" + std::to_string(timer.calls) + " calls]##subtree_" + timer.path;
                if (ImGui::Selectable(entry.c_str(), is_selected)) {
                    path = timer.path;
                    changed = true;
                }
                if (is_selected)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        return changed;
    }

    static void drawTimerPathSelector(const char * label,
                                      const Snapshot & snapshot,
                                      std::string & path) {
        const TimerStats * selected = Timer::findTimer(snapshot, path);
        const char * preview = selected ? selected->path.c_str() : "<timer>";
        ImGui::SetNextItemWidth(360.0f);
        if (ImGui::BeginCombo(label, preview)) {
            for (const auto & timer : snapshot.timers) {
                const bool is_selected = timer.path == path;
                if (ImGui::Selectable(timer.path.c_str(), is_selected))
                    path = timer.path;
                if (is_selected)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
    }

    void drawDistributionBreadcrumb(const Snapshot & snapshot, const TimerStats & current) {
        std::vector<const TimerStats *> chain;
        const TimerStats * node = &current;
        while (node) {
            chain.push_back(node);
            if (node->parent_path.empty())
                break;
            node = Timer::findTimer(snapshot, node->parent_path);
        }
        std::reverse(chain.begin(), chain.end());

        ImGui::TextDisabled("Distribution:");
        ImGui::SameLine();
        for (std::size_t i = 0; i < chain.size(); ++i) {
            if (i > 0) {
                ImGui::TextDisabled(">");
                ImGui::SameLine();
            }
            ImGui::PushID(chain[i]->path.c_str());
            if (ImGui::SmallButton(chain[i]->label.c_str()))
                m_distribution_root_path = chain[i]->path;
            ImGui::PopID();
            if (i + 1 < chain.size())
                ImGui::SameLine();
        }
    }

    bool branchExpanded(const std::string & path) const {
        auto found = m_branch_expanded.find(path);
        return found == m_branch_expanded.end() ? true : found->second;
    }

    static bool hasChildren(const Snapshot & snapshot, const std::string & path) {
        for (const auto & timer : snapshot.timers) {
            if (timer.parent_path == path)
                return true;
        }
        return false;
    }

    bool isPathVisible(const std::string & path) const {
        std::string current = path;
        while (!current.empty()) {
            auto found = m_visibility_overrides.find(current);
            if (found != m_visibility_overrides.end())
                return found->second;
            const std::size_t slash = current.rfind('/');
            if (slash == std::string::npos)
                break;
            current.resize(slash);
        }
        return true;
    }

    void setPathVisible(const std::string & path, bool visible) {
        const std::string prefix = path + "/";
        for (auto it = m_visibility_overrides.begin(); it != m_visibility_overrides.end();) {
            if (it->first.compare(0, prefix.size(), prefix) == 0)
                it = m_visibility_overrides.erase(it);
            else
                ++it;
        }
        m_visibility_overrides[path] = visible;
    }

    static const TimerStats * hottestTimer(const Snapshot & snapshot) {
        const TimerStats * best = nullptr;
        for (const auto & timer : snapshot.timers) {
            if (!best || timer.self_total_ms > best->self_total_ms)
                best = &timer;
        }
        return best;
    }

    double hotspotValue(const TimerStats & timer) const {
        switch (m_hotspot_metric) {
        case HotspotMetric::SelfTotal:       return timer.self_total_ms;
        case HotspotMetric::InclusiveTotal:  return timer.total_ms;
        case HotspotMetric::Mean:            return timer.mean_ms;
        case HotspotMetric::Max:             return timer.max_ms;
        case HotspotMetric::StdDev:          return timer.stddev_ms;
        case HotspotMetric::Calls:           return static_cast<double>(timer.calls);
        }
        return timer.self_total_ms;
    }


private:
    std::thread::id m_selected_id;

    CaptureConfig m_editor;
    bool m_editor_valid = false;
    bool m_editor_dirty = false;
    HotspotMetric m_hotspot_metric = HotspotMetric::SelfTotal;

    bool m_show_filters = false;
    bool m_show_advanced = false;

    std::string m_distribution_root_path;
    std::string m_frame_root_path;
    std::string m_frame_parent_path;
    std::string m_timeline_root_path;

    int m_inspect_call = 1;
    bool m_breakdown_per_call = true;

    std::map<std::string, bool> m_branch_expanded;
    std::map<std::string, bool> m_visibility_overrides;
    std::string m_selected_row_path;

    SnapshotPtr m_baseline;
    profiling::RunCollection m_saved_runs;
    profiling::RunInspector m_run_inspector;
    std::map<std::thread::id,std::uint64_t> m_last_archived_index;
    bool m_open_inspector=false;
    int m_compare_baseline=0;
    int m_compare_candidate=0;
    char m_compare_import_file[1024]={};
    std::string m_action_status;

    char m_timer_filter[256];
    char m_value_filter[256];
    char m_filter_window_text[256] = {};

    FramePlotCache m_frame_cache;

    std::size_t m_timeline_draw_limit = 50000;
};

} // namespace assist::visual
