#pragma once
// A decision tree (docs/engine/ai.md): branches with a test, tried in order; the first branch whose
// test passes is taken (a branch without a test always passes) and its children tried the same way,
// down to a leaf (a node without children). The game builds the tree in C++ over its own context
// (what the agent knows) and acts on the chosen leaf; the engine only walks it.
//
//   using T = DecisionTree<BotView>;
//   T tree("bot", {                                   // the brain type: shown and editable in the editor
//       T::branch("under attack", "hit, or an enemy in sight", [](const BotView& v) { return v.hurt; }, {
//           T::leaf("retreat", "health below 30%", [](const BotView& v) { return v.health < 0.3f; }),
//           T::leaf("fight"),
//       }),
//       T::leaf("wander"),
//   });
//   const Decision d = tree.decide(view);   // d.leaf "fight", d.path "under attack > fight"
//   if (setDecision(brain, d)) ...           // changed since last think
//
// A tree with no leaf reached (every test failed) decides "" (Decision::none()).
//
// A named tree (built with its brain type) registers its shape for the editor's Brain tab, follows
// the node edits (brain_trace.h: a branch switched off is never tried, siblings in the edited order)
// and records its walk while the tracked agent thinks. A tree without a name is only walked.
#include <dangine/ai/brain_trace.h>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace dangine {

struct Decision {
    std::string leaf; // the chosen leaf's name, "" when none was reached
    std::string path; // every node taken, "a > b > leaf"
    bool none() const { return leaf.empty(); }
};

template <class Ctx>
class DecisionTree {
public:
    using Test = std::function<bool(const Ctx&)>;

    struct Node {
        std::string name;
        std::string why;            // the test in words (the editor shows it)
        Test test;                  // empty: always taken
        std::vector<Node> children; // empty: a leaf
        int index = -1;             // walk order (set by the tree)
        std::string path;           // "a > b" (set by the tree)
    };

    static Node branch(std::string name, std::string why, Test test, std::vector<Node> children) {
        return Node{std::move(name), std::move(why), std::move(test), std::move(children)};
    }
    static Node branch(std::string name, Test test, std::vector<Node> children) { return branch(std::move(name), {}, std::move(test), std::move(children)); }
    static Node branch(std::string name, std::vector<Node> children) { return branch(std::move(name), {}, {}, std::move(children)); }
    static Node leaf(std::string name, std::string why, Test test) { return Node{std::move(name), std::move(why), std::move(test), {}}; }
    static Node leaf(std::string name, Test test = {}) { return leaf(std::move(name), {}, std::move(test)); }

    DecisionTree() = default;
    explicit DecisionTree(std::vector<Node> roots) : roots_(std::move(roots)) { number(); }
    DecisionTree(std::string type, std::vector<Node> roots) : type_(std::move(type)), roots_(std::move(roots)) {
        number();
        registerBrainTree(type_, shape());
    }

    const std::string& type() const { return type_; }
    int size() const { return count_; }

    // The nodes in walk order, for the editor.
    std::vector<TreeNodeInfo> shape() const {
        std::vector<TreeNodeInfo> out(static_cast<std::size_t>(count_));
        const std::function<void(const std::vector<Node>&, int, int)> add = [&](const std::vector<Node>& nodes, int parent, int depth) {
            for (const Node& n : nodes) {
                out[static_cast<std::size_t>(n.index)] = {n.name, n.why, n.path, parent, depth, n.children.empty()};
                add(n.children, n.index, depth + 1);
            }
        };
        add(roots_, -1, 0);
        return out;
    }

    Decision decide(const Ctx& ctx) const {
        Decision d;
        const bool named = !type_.empty();
        if (named) refreshEdits();
        const bool record = named && thinkRecording();
        std::vector<NodeResult> walked;
        if (record) walked.assign(static_cast<std::size_t>(count_), NodeResult::NotReached);
        walk(roots_, ctx, d, named, record ? &walked : nullptr);
        if (record) recordWalk(d.path, d.leaf, std::move(walked));
        return d;
    }

private:
    void number() {
        count_ = 0;
        const std::function<void(std::vector<Node>&, const std::string&)> go = [&](std::vector<Node>& nodes, const std::string& above) {
            for (Node& n : nodes) {
                n.index = count_++;
                n.path = above.empty() ? n.name : above + " > " + n.name;
                go(n.children, n.path);
            }
        };
        go(roots_, "");
    }

    // The node edits, re-read when the table moved.
    void refreshEdits() const {
        const std::uint64_t v = brainNodeEditsVersion();
        if (v == editsVersion_ && edits_.size() == static_cast<std::size_t>(count_)) return;
        editsVersion_ = v;
        edits_.assign(static_cast<std::size_t>(count_), NodeEdit{});
        anyEdit_ = false;
        const std::function<void(const std::vector<Node>&)> read = [&](const std::vector<Node>& nodes) {
            for (const Node& n : nodes) {
                const NodeEdit e = brainNodeEdit(type_, n.path);
                edits_[static_cast<std::size_t>(n.index)] = e;
                anyEdit_ |= e != NodeEdit{};
                read(n.children);
            }
        };
        read(roots_);
    }

    bool walk(const std::vector<Node>& nodes, const Ctx& ctx, Decision& d, bool named, std::vector<NodeResult>* rec) const {
        // In the edited order when there are edits (a stable sort: unordered nodes keep their place).
        std::vector<const Node*> order;
        order.reserve(nodes.size());
        for (const Node& n : nodes) order.push_back(&n);
        if (named && anyEdit_)
            std::stable_sort(order.begin(), order.end(), [&](const Node* a, const Node* b) {
                const int oa = edits_[static_cast<std::size_t>(a->index)].order, ob = edits_[static_cast<std::size_t>(b->index)].order;
                return (oa < 0 ? static_cast<int>(a - nodes.data()) : oa) < (ob < 0 ? static_cast<int>(b - nodes.data()) : ob);
            });
        for (const Node* np : order) {
            const Node& n = *np;
            const auto mark = [&](NodeResult r) { if (rec) (*rec)[static_cast<std::size_t>(n.index)] = r; };
            if (named && anyEdit_ && !edits_[static_cast<std::size_t>(n.index)].enabled) { mark(NodeResult::Off); continue; }
            if (n.test && !n.test(ctx)) { mark(NodeResult::Failed); continue; }
            const std::size_t at = d.path.size();
            d.path += d.path.empty() ? n.name : " > " + n.name;
            if (n.children.empty()) {
                d.leaf = n.name;
                mark(NodeResult::Taken);
                return true;
            }
            if (walk(n.children, ctx, d, named, rec)) {
                mark(NodeResult::Taken);
                return true;
            }
            mark(NodeResult::Passed);
            d.path.resize(at); // a branch whose children all failed: try its next sibling
        }
        return false;
    }

    std::string type_;
    std::vector<Node> roots_;
    int count_ = 0;
    mutable std::vector<NodeEdit> edits_; // per node (index)
    mutable std::uint64_t editsVersion_ = ~std::uint64_t{0};
    mutable bool anyEdit_ = false;
};

} // namespace dangine
