#pragma once
#include <algorithm>
#include <fstream>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>
using namespace std;

// Cleans one word: trims spaces, makes it lowercase, rejects anything not a-z.
inline string normalize(const string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == string::npos) throw invalid_argument("Enter a word or prefix.");
    const auto last = text.find_last_not_of(" \t\r\n");
    string word = text.substr(first, last - first + 1);
    for (char& c : word) {
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        if (c < 'a' || c > 'z') throw invalid_argument("Use one English word: letters A-Z only.");
    }
    return word;
}

// ---------------- 1. TRIE (tree): fast search and autocomplete ----------------
class Trie {
    struct Node {
        unique_ptr<Node> children[26];   // array: one slot per letter a-z
        bool terminal = false;           // true = a word ends here
    };
    Node root;
    int nodes = 1;

    // Walk down letter by letter. Returns nullptr if the path does not exist.
    Node* follow(const string& prefix) {
        Node* current = &root;
        for (char c : prefix) {
            current = current->children[c - 'a'].get();
            if (!current) return nullptr;
        }
        return current;
    }
    // Depth-first search from a to z: collects up to 5 words in alphabetical order.
    void collect(Node* node, string word, vector<string>& result) {
        if (result.size() == 5) return;
        if (node->terminal) result.push_back(word);
        for (int i = 0; i < 26; ++i)
            if (node->children[i]) collect(node->children[i].get(), word + char('a' + i), result);
    }
public:
    // Create the missing nodes along the path, then mark the last one.
    void insert(const string& word) {
        Node* current = &root;
        for (char c : word) {
            auto& child = current->children[c - 'a'];
            if (!child) { child = make_unique<Node>(); ++nodes; }
            current = child.get();
        }
        current->terminal = true;
    }
    // A word is found only if its path exists and its last node is marked.
    bool contains(const string& word) {
        Node* node = follow(word);
        return node && node->terminal;
    }
    // Unmark the word. Its nodes stay, because other words may share them.
    void remove(const string& word) {
        if (contains(word)) follow(word)->terminal = false;
    }
    vector<string> autocomplete(const string& prefix) {
        vector<string> result;
        if (Node* node = follow(prefix)) collect(node, prefix, result);
        return result;
    }
    int nodeCount() { return nodes; }
};

// ---------------- 2. LINKED LIST: all words, visited one by one by the spell checker ----------------
struct ListNode { string word; ListNode* next; };
struct LinkedList {
    ListNode* head = nullptr;
    int count = 0;
    void insert(const string& word) { head = new ListNode{word, head}; ++count; }   // add at the front
    void remove(const string& word) {
        ListNode *current = head, *previous = nullptr;
        while (current && current->word != word) { previous = current; current = current->next; }
        if (!current) return;                                  // empty list, or word not found
        if (previous) previous->next = current->next;          // skip over the node
        else head = current->next;                             // the first node is being removed
        delete current;
        --count;
    }
    ~LinkedList() { while (head) { ListNode* next = head->next; delete head; head = next; } }
};

// ---------------- EDIT DISTANCE (dynamic programming) ----------------
// Fewest insert / delete / replace steps to turn a into b. Keeps only two rows of the table.
inline int editDistance(const string& a, const string& b) {
    vector<int> previous(b.size() + 1), current(b.size() + 1);
    iota(previous.begin(), previous.end(), 0);            // 0,1,2,3,...
    for (size_t i = 1; i <= a.size(); ++i) {
        current[0] = int(i);
        for (size_t j = 1; j <= b.size(); ++j) {
            int replace = previous[j - 1] + (a[i - 1] != b[j - 1]);
            current[j] = min({previous[j] + 1, current[j - 1] + 1, replace});   // delete, insert, replace
        }
        previous.swap(current);
    }
    return previous.back();
}

struct Suggestion { string word; int distance; };
struct SpellResult { bool found; vector<Suggestion> suggestions; };

// ---------------- INSERTION SORT: closest first, ties in alphabetical order ----------------
inline bool comesBefore(const Suggestion& a, const Suggestion& b) {
    return a.distance < b.distance || (a.distance == b.distance && a.word < b.word);
}
inline void insertionSort(vector<Suggestion>& list) {
    for (int i = 1; i < (int)list.size(); ++i)
        for (int j = i; j > 0 && comesBefore(list[j], list[j - 1]); --j) swap(list[j], list[j - 1]);
}

// ---------------- DICTIONARY: uses everything above ----------------
class Dictionary {
    Trie trie;
    LinkedList words;
public:
    explicit Dictionary(const vector<string>& entries) {
        for (const auto& word : entries) addWord(word);
        if (size() == 0) throw runtime_error("The dictionary is empty.");
    }
    // Reads the word file, one word per line.
    static vector<string> readFile(const string& path) {
        ifstream file(path);
        if (!file) throw runtime_error("Cannot open data/dictionary.txt. Extract the complete project before starting.");
        vector<string> entries;
        string line;
        while (getline(file, line)) {
            if (line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);              // remove hidden BOM
            if (line.find_first_not_of(" \t\r\n") == string::npos) continue;            // skip blank lines
            try { entries.push_back(normalize(line)); }
            catch (const invalid_argument&) { throw runtime_error("Invalid dictionary word: " + line); }
        }
        return entries;
    }
    bool addWord(const string& input) {              // false = already there
        string word = normalize(input);
        if (trie.contains(word)) return false;
        trie.insert(word); words.insert(word);
        return true;
    }
    bool removeWord(const string& input) {           // false = not in the dictionary
        string word = normalize(input);
        if (!trie.contains(word)) return false;
        trie.remove(word); words.remove(word);
        return true;
    }
    vector<string> autocomplete(const string& prefix) { return trie.autocomplete(normalize(prefix)); }

    SpellResult check(const string& input) {
        string word = normalize(input);
        if (trie.contains(word)) return {true, {}};
        // Not found: compare with every word, keep the close ones, show the best 5.
        vector<Suggestion> close;
        for (ListNode* node = words.head; node; node = node->next) {
            int distance = editDistance(word, node->word);
            if (distance <= 2) close.push_back({node->word, distance});
        }
        insertionSort(close);
        if (close.size() > 5) close.resize(5);
        return {false, close};
    }
    int size() { return words.count; }
    int nodeCount() { return trie.nodeCount(); }
};
