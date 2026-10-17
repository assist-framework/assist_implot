#pragma once
// Neutral capture/run data shared by live ShowStats and offline Assist Test.
// No profiler singleton, CUDA, SOFA, ImGui, or numerical-test status dependency.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace assist::visual::profiling {

struct Sample {
    double step=0.0;
    double value=0.0;
};
struct Metric {
    double value=0.0;
    std::string unit;
};
struct Run {
    std::string id;
    std::string label;
    std::string source;
    std::map<std::string,Metric> metrics;
    std::map<std::string,std::vector<Sample>> series;
};
struct Delta {
    std::optional<double> baseline;
    std::optional<double> candidate;
    std::optional<double> absolute;
    std::optional<double> percent;
    std::string unit;
};

inline std::string csvEscape(const std::string& text) {
    std::string out="\"";
    for(char c:text) { if(c=='"')out+='\"';out+=c; }
    return out+"\"";
}
inline std::vector<std::string> csvColumns(const std::string& line) {
    std::vector<std::string> columns;
    std::string value;
    bool quoted=false;
    for(std::size_t i=0;i<line.size();++i) {
        const char c=line[i];
        if(c=='"') {
            if(quoted && i+1<line.size() && line[i+1]=='"') {
                value+='"';++i;
            } else quoted=!quoted;
        } else if(c==',' && !quoted) {
            columns.push_back(value);value.clear();
        } else value+=c;
    }
    if(quoted) throw std::runtime_error("unterminated quoted CSV field");
    columns.push_back(value);
    return columns;
}
inline std::optional<double> number(const std::string& value) {
    if(value.empty() || value=="NA" || value=="N/A") return {};
    try {
        std::size_t n=0;
        const double d=std::stod(value,&n);
        if(n==value.size() && std::isfinite(d))return d;
    } catch(...) {}
    return {};
}
inline std::string unitFor(const std::string& key) {
    if(key.size()>=3 && key.substr(key.size()-3)=="_ms") return "ms";
    if(key.find("bytes")!=std::string::npos) return "bytes";
    if(key.find("percent")!=std::string::npos) return "%";
    return {};
}
inline void addMetric(Run& run,std::string name,double value,std::string unit={}) {
    if(std::isfinite(value))
        run.metrics[std::move(name)]={value,std::move(unit)};
}
inline void addSample(Run& run,const std::string& name,double step,double value) {
    if(std::isfinite(step) && std::isfinite(value))
        run.series[name].push_back({step,value});
}
class RunCollection {
public:
    const std::vector<Run>& runs() const { return m_runs; }
    void clear(){m_runs.clear();}
    void upsert(Run run) {
        if(run.id.empty())throw std::invalid_argument("Profiler run requires nonempty ID");
        auto it=std::find_if(m_runs.begin(),m_runs.end(),[&](const Run& r){return r.id==run.id;});
        if(it==m_runs.end())m_runs.push_back(std::move(run));
        else *it=std::move(run);
    }
    // Only automatically retained live captures are evicted. Imported solver
    // benchmarks use different identifiers and survive this bounded ring.
    std::size_t retainNewestMatching(const std::string& prefix,std::size_t capacity) {
        const auto count=matchingCount(prefix);
        const auto excess=count>capacity?count-capacity:0;
        std::size_t removed=0;
        for(auto it=m_runs.begin();it!=m_runs.end() && removed<excess;) {
            if(it->id.compare(0,prefix.size(),prefix)==0) {
                it=m_runs.erase(it);++removed;
            } else ++it;
        }
        return removed;
    }
    std::size_t matchingCount(const std::string& prefix) const {
        return static_cast<std::size_t>(std::count_if(m_runs.begin(),m_runs.end(),
            [&](const Run& run){
                return run.id.compare(0,prefix.size(),prefix)==0;
            }));
    }
    bool contains(const std::string& id) const {
        return std::any_of(m_runs.begin(),m_runs.end(),
            [&](const Run& r){return r.id==id;});
    }
    std::map<std::string,Delta> compare(std::size_t base,std::size_t other) const {
        if(base>=m_runs.size() || other>=m_runs.size())
            throw std::out_of_range("Profiler comparison index outside run list");
        std::map<std::string,Delta> result;
        for(const auto& [key,m]:m_runs[base].metrics) {
            auto& d=result[key];d.baseline=m.value;d.unit=m.unit;
        }
        for(const auto& [key,m]:m_runs[other].metrics) {
            auto& d=result[key];d.candidate=m.value;
            if(d.unit.empty())d.unit=m.unit;
        }
        for(auto& [key,d]:result) {
            if(!d.baseline || !d.candidate)continue; // absent metrics stay N/A
            d.absolute=*d.candidate-*d.baseline;
            if(*d.baseline!=0.0)
                d.percent=100.0*(*d.absolute)/std::abs(*d.baseline);
        }
        return result;
    }

    std::map<double,Delta> compareSeries(std::size_t base,std::size_t other,
                                         const std::string& name) const {
        if(base>=m_runs.size() || other>=m_runs.size())
            throw std::out_of_range("Profiler run series index");
        std::map<double,Delta> data;
        const auto consume=[&](const Run& run,bool isBase) {
            const auto it=run.series.find(name);
            if(it==run.series.end())return;
            for(const auto& sample:it->second) {
                auto& d=data[sample.step];
                d.unit=unitFor(name);
                if(isBase)d.baseline=sample.value;
                else d.candidate=sample.value;
            }
        };
        consume(m_runs[base],true);consume(m_runs[other],false);
        for(auto& [step,d]:data) {
            if(!d.baseline || !d.candidate)continue;
            d.absolute=*d.candidate-*d.baseline;
            if(*d.baseline!=0.0)
                d.percent=100.0*(*d.absolute)/std::abs(*d.baseline);
        }
        return data;
    }

    // Import standard solver_metrics.csv: step 0 is aggregate, positive steps
    // are samples. Does not assume absence of hooks means a measured zero.
    std::size_t importSolverMetricsCsv(const std::string& filename) {
        std::ifstream in(filename);
        if(!in)throw std::runtime_error("Cannot open profiler CSV: "+filename);
        std::string line;
        if(!std::getline(in,line))throw std::runtime_error("Empty profiler CSV");
        const auto headers=csvColumns(line);
        const auto index=[&](const std::string& name)->std::size_t {
            auto it=std::find(headers.begin(),headers.end(),name);
            if(it==headers.end())throw std::runtime_error("Missing CSV column: "+name);
            return static_cast<std::size_t>(it-headers.begin());
        };
        const auto pair=index("pair"),side=index("side"),repeat=index("repeat"),step=index("step");
        std::map<std::string,Run> imported;
        while(std::getline(in,line)) {
            if(line.empty())continue;
            const auto cols=csvColumns(line);
            if(cols.size()!=headers.size())throw std::runtime_error("Invalid profiler CSV row width");
            const auto stepIndex=number(cols[step]);
            if(!stepIndex || *stepIndex<0 || std::floor(*stepIndex)!=*stepIndex)
                throw std::runtime_error("Invalid profiler step index");
            const std::string id=cols[pair]+"|"+cols[side]+"|"+cols[repeat];
            auto& run=imported[id];
            run.id=id;
            run.label=cols[pair]+" / "+cols[side]+" / r"+cols[repeat];
            run.source=filename;
            for(std::size_t k=0;k<cols.size();++k) {
                if(k==pair||k==side||k==repeat||k==step)continue;
                const auto value=number(cols[k]);
                if(!value)continue;
                if(*stepIndex==0.0)
                    addMetric(run,headers[k],*value,unitFor(headers[k]));
                else addSample(run,headers[k],*stepIndex,*value);
            }
        }
        for(auto& [id,run]:imported)upsert(std::move(run));
        return imported.size();
    }

    // Optional detailed operation file beside solver_metrics.csv. It is not
    // needed for loading aggregate metrics; missing stages stay unavailable.
    std::size_t importSolverOperationsCsv(const std::string& filename) {
        std::ifstream in(filename);
        if(!in)throw std::runtime_error("Cannot open profiler operations: "+filename);
        std::string line;
        if(!std::getline(in,line))throw std::runtime_error("Empty operations CSV");
        const auto head=csvColumns(line);
        const auto index=[&](const std::string& key)->std::size_t {
            const auto it=std::find(head.begin(),head.end(),key);
            if(it==head.end())throw std::runtime_error("Missing operations column: "+key);
            return static_cast<std::size_t>(it-head.begin());
        };
        const auto pair=index("pair"),side=index("side"),repeat=index("repeat");
        const auto step=index("step"),type=index("type"),name=index("name");
        const auto calls=index("calls"),ms=index("duration_ms");
        std::size_t records=0;
        while(std::getline(in,line)) {
            if(line.empty())continue;
            const auto cols=csvColumns(line);
            if(cols.size()!=head.size())
                throw std::runtime_error("Invalid operations CSV row width");
            const auto stepNumber=number(cols[step]);
            if(!stepNumber || *stepNumber<0 || std::floor(*stepNumber)!=*stepNumber)
                throw std::runtime_error("Invalid operation step index");
            const auto id=cols[pair]+"|"+cols[side]+"|"+cols[repeat];
            auto it=std::find_if(m_runs.begin(),m_runs.end(),[&](const Run& r) {
                return r.id==id;
            });
            if(it==m_runs.end()) {
                Run run;
                run.id=id;
                run.label=cols[pair]+" / "+cols[side]+" / r"+cols[repeat];
                run.source=filename;
                m_runs.push_back(std::move(run));
                it=m_runs.end()-1;
            }
            const std::string prefix=cols[type]+"/"+cols[name]+"/";
            const auto n=number(cols[calls]),t=number(cols[ms]);
            if(*stepNumber==0.0) {
                if(n)addMetric(*it,prefix+"calls",*n);
                if(t)addMetric(*it,prefix+"duration_ms",*t,"ms");
            } else {
                if(n)addSample(*it,prefix+"calls",*stepNumber,*n);
                if(t)addSample(*it,prefix+"duration_ms",*stepNumber,*t);
            }
            ++records;
        }
        return records;
    }
    std::size_t importSolverBundle(const std::string& metricsFilename) {
        const auto count=importSolverMetricsCsv(metricsFilename);
        const auto operations=(std::filesystem::path(metricsFilename).parent_path()/
                               "solver_operations.csv");
        std::error_code ec;
        if(std::filesystem::is_regular_file(operations,ec) && !ec)
            importSolverOperationsCsv(operations.string());
        return count;
    }

    bool exportSeriesComparisonCsv(const std::string& filename,
                                   std::size_t base,std::size_t other) const {
        std::ofstream out(filename,std::ios::trunc);
        if(!out)return false;
        out<<"baseline,candidate,metric,step,unit,baseline_value,candidate_value,delta,delta_percent\n";
        if(base>=m_runs.size() || other>=m_runs.size())
            throw std::out_of_range("Profiler comparison index");
        std::set<std::string> keys;
        for(const auto& [key,v]:m_runs[base].series)keys.insert(key);
        for(const auto& [key,v]:m_runs[other].series)keys.insert(key);
        const auto fmt=[](const std::optional<double>& x)->std::string {
            if(!x)return "NA";
            std::ostringstream ss;ss.precision(15);ss<<*x;return ss.str();
        };
        for(const auto& key:keys) {
            for(const auto& [step,d]:compareSeries(base,other,key)) {
                out<<csvEscape(m_runs[base].label)<<','
                   <<csvEscape(m_runs[other].label)<<','<<csvEscape(key)<<','
                   <<step<<','<<csvEscape(d.unit)<<','<<fmt(d.baseline)<<','
                   <<fmt(d.candidate)<<','<<fmt(d.absolute)<<','
                   <<fmt(d.percent)<<'\n';
            }
        }
        return static_cast<bool>(out);
    }

    bool exportComparisonCsv(const std::string& filename,std::size_t base,std::size_t other) const {
        std::ofstream out(filename,std::ios::trunc);
        if(!out)return false;
        out<<"baseline,candidate,metric,unit,baseline_value,candidate_value,delta,delta_percent\n";
        const auto values=compare(base,other);
        const auto fmt=[](const std::optional<double>& n)->std::string {
            if(!n)return "NA";
            std::ostringstream s;s.precision(15);s<<*n;return s.str();
        };
        for(const auto& [key,d]:values)
            out<<csvEscape(m_runs[base].label)<<','<<csvEscape(m_runs[other].label)<<','
               <<csvEscape(key)<<','<<csvEscape(d.unit)<<','
               <<fmt(d.baseline)<<','<<fmt(d.candidate)<<','<<fmt(d.absolute)<<','
               <<fmt(d.percent)<<'\n';
        return static_cast<bool>(out);
    }

private:
    std::vector<Run> m_runs;
};

} // namespace assist::visual::profiling
