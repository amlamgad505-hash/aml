// =====================================================================
//  Social Network Simulator - Data Structures Project (C++17)
//  All data structures are implemented from scratch (no STL containers).
//
//  Data structures used:
//   1. Dynamic Array   -> users list, posts list, heap storage
//   2. Linked List     -> friends, comments, likes, hash buckets
//   3. Stack           -> Undo (friend add/remove, like)
//   4. Queue           -> BFS (degrees of separation)
//   5. Hash Table      -> username -> user id (chaining)
//   6. Graph           -> friendships (adjacency list)
//   7. BST             -> users sorted alphabetically
//   8. Trie            -> username autocomplete
//   9. Max Heap        -> feed, trending posts, popular users, suggestions
//  10. Algorithms      -> BFS, DFS (connected components),
//                         Bubble Sort, Linear Search
//
//  Compile:  g++ -std=c++17 -O2 social_network_ds.cpp -o sns
//  Run:      ./sns
// =====================================================================

#include <cstdlib>
#include <ctime>
#include <iostream>
#include <string>

using namespace std;

// ---------------------------------------------------------------------
// 1. Dynamic Array (like vector, grows by doubling)
// ---------------------------------------------------------------------
template <typename T>
class DynamicArray {
private:
    T* data;
    int cap;
    int n;

    void grow() {
        cap *= 2;
        T* bigger = new T[cap];
        for (int i = 0; i < n; i++) bigger[i] = data[i];
        delete[] data;
        data = bigger;
    }

public:
    DynamicArray() : cap(4), n(0) { data = new T[cap]; }
    DynamicArray(const DynamicArray&) = delete;
    DynamicArray& operator=(const DynamicArray&) = delete;
    ~DynamicArray() { delete[] data; }

    void push_back(const T& v) {
        if (n == cap) grow();
        data[n++] = v;
    }
    void pop_back() { if (n > 0) n--; }
    T& operator[](int i) { return data[i]; }
    const T& operator[](int i) const { return data[i]; }
    int size() const { return n; }
    bool empty() const { return n == 0; }
};

// ---------------------------------------------------------------------
// 2. Singly Linked List
// ---------------------------------------------------------------------
template <typename T>
class LinkedList {
public:
    struct Node {
        T val;
        Node* next;
        Node(const T& v) : val(v), next(nullptr) {}
    };

    Node* head;
    Node* tail;
    int count;

    LinkedList() : head(nullptr), tail(nullptr), count(0) {}
    LinkedList(const LinkedList&) = delete;
    LinkedList& operator=(const LinkedList&) = delete;
    ~LinkedList() {
        Node* cur = head;
        while (cur) {
            Node* nx = cur->next;
            delete cur;
            cur = nx;
        }
    }

    void push_front(const T& v) {
        Node* nd = new Node(v);
        nd->next = head;
        head = nd;
        if (!tail) tail = nd;
        count++;
    }

    void push_back(const T& v) {
        Node* nd = new Node(v);
        if (tail) tail->next = nd;
        else head = nd;
        tail = nd;
        count++;
    }

    T pop_front() {  // caller must check !empty()
        Node* nd = head;
        T v = nd->val;
        head = nd->next;
        if (!head) tail = nullptr;
        delete nd;
        count--;
        return v;
    }

    bool contains(const T& v) const {
        for (Node* c = head; c; c = c->next)
            if (c->val == v) return true;
        return false;
    }

    bool remove(const T& v) {
        Node* prev = nullptr;
        Node* cur = head;
        while (cur) {
            if (cur->val == v) {
                if (prev) prev->next = cur->next;
                else head = cur->next;
                if (cur == tail) tail = prev;
                delete cur;
                count--;
                return true;
            }
            prev = cur;
            cur = cur->next;
        }
        return false;
    }

    int size() const { return count; }
    bool empty() const { return count == 0; }
};

// ---------------------------------------------------------------------
// 3. Stack (built on the linked list, LIFO)
// ---------------------------------------------------------------------
template <typename T>
class Stack {
private:
    LinkedList<T> list;

public:
    void push(const T& v) { list.push_front(v); }
    T pop() { return list.pop_front(); }
    bool empty() const { return list.empty(); }
    int size() const { return list.size(); }
};

// ---------------------------------------------------------------------
// 4. Queue (built on the linked list, FIFO)
// ---------------------------------------------------------------------
template <typename T>
class Queue {
private:
    LinkedList<T> list;

public:
    void enqueue(const T& v) { list.push_back(v); }
    T dequeue() { return list.pop_front(); }
    bool empty() const { return list.empty(); }
    int size() const { return list.size(); }
};

// ---------------------------------------------------------------------
// 5. Hash Table (separate chaining): string key -> int value
// ---------------------------------------------------------------------
class HashTable {
private:
    struct Entry {
        string key;
        int value;
    };
    static const int SIZE = 211;
    LinkedList<Entry> buckets[SIZE];

    int hashOf(const string& s) const {
        unsigned long h = 5381;
        for (size_t i = 0; i < s.size(); i++)
            h = h * 33 + (unsigned char)s[i];
        return (int)(h % SIZE);
    }

public:
    bool put(const string& key, int value) {
        int h = hashOf(key);
        for (auto* p = buckets[h].head; p; p = p->next) {
            if (p->val.key == key) {
                p->val.value = value;
                return false;  // updated existing
            }
        }
        buckets[h].push_back(Entry{key, value});
        return true;  // inserted new
    }

    int get(const string& key) const {  // -1 if not found
        int h = hashOf(key);
        for (auto* p = buckets[h].head; p; p = p->next)
            if (p->val.key == key) return p->val.value;
        return -1;
    }
};

// ---------------------------------------------------------------------
// 9. Max Heap (array based). Used for feed / trending / popularity
// ---------------------------------------------------------------------
struct HeapItem {
    int score;
    int id;
};

class MaxHeap {
private:
    DynamicArray<HeapItem> a;

    void siftUp(int i) {
        while (i > 0) {
            int p = (i - 1) / 2;
            if (a[p].score >= a[i].score) break;
            HeapItem tmp = a[p]; a[p] = a[i]; a[i] = tmp;
            i = p;
        }
    }

    void siftDown(int i) {
        int n = a.size();
        while (true) {
            int l = 2 * i + 1, r = l + 1, m = i;
            if (l < n && a[l].score > a[m].score) m = l;
            if (r < n && a[r].score > a[m].score) m = r;
            if (m == i) break;
            HeapItem tmp = a[m]; a[m] = a[i]; a[i] = tmp;
            i = m;
        }
    }

public:
    void insert(int score, int id) {
        a.push_back(HeapItem{score, id});
        siftUp(a.size() - 1);
    }

    HeapItem extractMax() {  // caller must check !empty()
        HeapItem top = a[0];
        a[0] = a[a.size() - 1];
        a.pop_back();
        if (!a.empty()) siftDown(0);
        return top;
    }

    bool empty() const { return a.empty(); }
};

// ---------------------------------------------------------------------
// 7. Binary Search Tree (users sorted alphabetically)
// ---------------------------------------------------------------------
class BST {
private:
    struct Node {
        string key;
        Node* left;
        Node* right;
    };
    Node* root;

    Node* insertRec(Node* n, const string& k) {
        if (!n) return new Node{k, nullptr, nullptr};
        if (k < n->key) n->left = insertRec(n->left, k);
        else if (k > n->key) n->right = insertRec(n->right, k);
        return n;
    }

    void inorderRec(Node* n, int& i) const {
        if (!n) return;
        inorderRec(n->left, i);
        cout << "  " << ++i << ". " << n->key << "\n";
        inorderRec(n->right, i);
    }

    void destroy(Node* n) {
        if (!n) return;
        destroy(n->left);
        destroy(n->right);
        delete n;
    }

public:
    BST() : root(nullptr) {}
    ~BST() { destroy(root); }
    void insert(const string& k) { root = insertRec(root, k); }
    void printSorted() const {
        int i = 0;
        inorderRec(root, i);
    }
};

// ---------------------------------------------------------------------
// 8. Trie (autocomplete, case-insensitive, ASCII usernames)
// ---------------------------------------------------------------------
class Trie {
private:
    struct Node {
        Node* child[128];
        bool isEnd;
        string name;
        Node() : isEnd(false) {
            for (int i = 0; i < 128; i++) child[i] = nullptr;
        }
        ~Node() {
            for (int i = 0; i < 128; i++) delete child[i];
        }
    };
    Node* root;

    static int idx(char c) {
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        return ((unsigned char)c) % 128;
    }

    void collect(Node* nd, int& found, int limit) const {
        if (!nd || found >= limit) return;
        if (nd->isEnd) {
            cout << "  " << nd->name << "\n";
            found++;
        }
        for (int i = 0; i < 128; i++)
            if (nd->child[i]) collect(nd->child[i], found, limit);
    }

public:
    Trie() { root = new Node(); }
    ~Trie() { delete root; }

    void insert(const string& word) {
        Node* cur = root;
        for (size_t i = 0; i < word.size(); i++) {
            int k = idx(word[i]);
            if (!cur->child[k]) cur->child[k] = new Node();
            cur = cur->child[k];
        }
        cur->isEnd = true;
        cur->name = word;
    }

    int autocomplete(const string& prefix, int limit = 10) const {
        Node* cur = root;
        for (size_t i = 0; i < prefix.size(); i++) {
            cur = cur->child[idx(prefix[i])];
            if (!cur) return 0;
        }
        int found = 0;
        collect(cur, found, limit);
        return found;
    }
};

// ---------------------------------------------------------------------
// Social network data (Graph + posts)
// ---------------------------------------------------------------------
struct Comment {
    int user;
    string text;
};

struct Post {
    int id;
    int author;
    string content;
    LinkedList<int> likes;        // user ids
    LinkedList<Comment> comments;
};

struct User {
    int id;
    string name;
    LinkedList<int> friends;      // graph adjacency list (user ids)
    LinkedList<int> posts;        // post ids (newest first)
};

struct Action {  // for undo
    int type;    // 1 = add friend, 2 = remove friend, 3 = like
    int a;       // user id
    int b;       // other user id, or post id for like
};

class SocialNetwork {
private:
    DynamicArray<User*> users;
    DynamicArray<Post*> posts;
    HashTable index;
    Trie trie;
    BST bst;
    Stack<Action> undoStack;
    bool recording;

    // ----- low level operations (no validation / no undo recording) -----
    void linkFriends(int a, int b) {
        users[a]->friends.push_back(b);
        users[b]->friends.push_back(a);
    }
    void unlinkFriends(int a, int b) {
        users[a]->friends.remove(b);
        users[b]->friends.remove(a);
    }

    void printPost(Post* p) const {
        cout << "[#" << p->id << "] " << users[p->author]->name << ": "
             << p->content << " (likes: " << p->likes.size()
             << ", comments: " << p->comments.size() << ")\n";
        for (auto* c = p->comments.head; c; c = c->next)
            cout << "     - " << users[c->val.user]->name << ": "
                 << c->val.text << "\n";
    }

public:
    SocialNetwork() : recording(true) {}

    ~SocialNetwork() {
        for (int i = 0; i < users.size(); i++) delete users[i];
        for (int i = 0; i < posts.size(); i++) delete posts[i];
    }

    int userCount() const { return users.size(); }

    int findUser(const string& name) const { return index.get(name); }

    // ----- users -----
    bool addUser(const string& name) {
        if (name.empty() || findUser(name) != -1) return false;
        User* u = new User();
        u->id = users.size();
        u->name = name;
        users.push_back(u);
        index.put(name, u->id);
        trie.insert(name);
        bst.insert(name);
        return true;
    }

    // ----- friendships (Graph edges) -----
    bool addFriend(const string& na, const string& nb) {
        int a = findUser(na), b = findUser(nb);
        if (a == -1 || b == -1 || a == b) return false;
        if (users[a]->friends.contains(b)) return false;
        linkFriends(a, b);
        if (recording) undoStack.push(Action{1, a, b});
        return true;
    }

    bool removeFriend(const string& na, const string& nb) {
        int a = findUser(na), b = findUser(nb);
        if (a == -1 || b == -1 || !users[a]->friends.contains(b)) return false;
        unlinkFriends(a, b);
        if (recording) undoStack.push(Action{2, a, b});
        return true;
    }

    // ----- posts -----
    int createPost(const string& name, const string& content) {
        int u = findUser(name);
        if (u == -1) return 0;
        Post* p = new Post();
        p->id = posts.size() + 1;
        p->author = u;
        p->content = content;
        posts.push_back(p);
        users[u]->posts.push_front(p->id);
        return p->id;
    }

    bool likePost(const string& name, int postId) {
        int u = findUser(name);
        if (u == -1 || postId < 1 || postId > posts.size()) return false;
        Post* p = posts[postId - 1];
        if (p->likes.contains(u)) return false;
        p->likes.push_back(u);
        if (recording) undoStack.push(Action{3, u, postId});
        return true;
    }

    bool commentPost(const string& name, int postId, const string& text) {
        int u = findUser(name);
        if (u == -1 || postId < 1 || postId > posts.size()) return false;
        posts[postId - 1]->comments.push_back(Comment{u, text});
        return true;
    }

    // ----- Undo (Stack) -----
    void undo() {
        if (undoStack.empty()) {
            cout << "Nothing to undo\n";
            return;
        }
        Action act = undoStack.pop();
        if (act.type == 1) {
            unlinkFriends(act.a, act.b);
            cout << "Undone: friendship between " << users[act.a]->name
                 << " and " << users[act.b]->name << "\n";
        } else if (act.type == 2) {
            linkFriends(act.a, act.b);
            cout << "Undone: removal of friendship between "
                 << users[act.a]->name << " and " << users[act.b]->name << "\n";
        } else {
            posts[act.b - 1]->likes.remove(act.a);
            cout << "Undone: like by " << users[act.a]->name
                 << " on post #" << act.b << "\n";
        }
    }

    // ----- Feed (Max Heap by post id = newest first) -----
    void showFeed(const string& name, int limit = 10) const {
        int u = findUser(name);
        if (u == -1) { cout << "User not found\n"; return; }

        MaxHeap heap;
        for (auto* f = users[u]->friends.head; f; f = f->next)
            for (auto* p = users[f->val]->posts.head; p; p = p->next)
                heap.insert(p->val, p->val);

        if (heap.empty()) { cout << "Feed is empty\n"; return; }
        for (int i = 0; i < limit && !heap.empty(); i++)
            printPost(posts[heap.extractMax().id - 1]);
    }

    // ----- Trending posts (Max Heap by likes/comments) -----
    void showTrending(int limit = 3) const {
        if (posts.empty()) { cout << "No posts yet\n"; return; }
        MaxHeap heap;
        for (int i = 0; i < posts.size(); i++)
            heap.insert(posts[i]->likes.size() * 10 + posts[i]->comments.size(), i);
        for (int i = 0; i < limit && !heap.empty(); i++)
            printPost(posts[heap.extractMax().id]);
    }

    // ----- Most popular users (Max Heap by number of friends) -----
    void mostPopular(int limit = 3) const {
        MaxHeap heap;
        for (int i = 0; i < users.size(); i++)
            heap.insert(users[i]->friends.size(), i);
        for (int i = 0; i < limit && !heap.empty(); i++) {
            HeapItem it = heap.extractMax();
            cout << users[it.id]->name << ": " << it.score << " friends\n";
        }
    }

    // ----- Friend suggestions (Graph + Max Heap) -----
    void suggestFriends(const string& name, int limit = 5) const {
        int me = findUser(name);
        if (me == -1) { cout << "User not found\n"; return; }

        int n = users.size();
        int* mutual = new int[n]();
        for (auto* f = users[me]->friends.head; f; f = f->next)
            for (auto* ff = users[f->val]->friends.head; ff; ff = ff->next)
                if (ff->val != me && !users[me]->friends.contains(ff->val))
                    mutual[ff->val]++;

        MaxHeap heap;
        for (int i = 0; i < n; i++)
            if (mutual[i] > 0) heap.insert(mutual[i], i);
        delete[] mutual;

        if (heap.empty()) { cout << "No suggestions\n"; return; }
        for (int i = 0; i < limit && !heap.empty(); i++) {
            HeapItem it = heap.extractMax();
            cout << users[it.id]->name << " (" << it.score
                 << " mutual friends)\n";
        }
    }

    // ----- Degrees of separation (BFS with Queue) -----
    void degreesOfSeparation(const string& na, const string& nb) const {
        int a = findUser(na), b = findUser(nb);
        if (a == -1 || b == -1) { cout << "User not found\n"; return; }

        int n = users.size();
        int* parent = new int[n];
        bool* visited = new bool[n]();
        for (int i = 0; i < n; i++) parent[i] = -1;

        Queue<int> q;
        q.enqueue(a);
        visited[a] = true;
        while (!q.empty()) {
            int cur = q.dequeue();
            if (cur == b) break;
            for (auto* f = users[cur]->friends.head; f; f = f->next) {
                if (!visited[f->val]) {
                    visited[f->val] = true;
                    parent[f->val] = cur;
                    q.enqueue(f->val);
                }
            }
        }

        if (!visited[b]) {
            cout << "No connection\n";
        } else {
            int* path = new int[n];
            int len = 0;
            for (int cur = b; cur != -1; cur = parent[cur]) path[len++] = cur;
            for (int i = len - 1; i >= 0; i--)
                cout << users[path[i]]->name << (i > 0 ? " -> " : "");
            cout << "  (" << len - 1 << " steps)\n";
            delete[] path;
        }
        delete[] parent;
        delete[] visited;
    }

    // ----- Connected components (DFS with Stack) -----
    void connectedComponents() const {
        int n = users.size();
        bool* visited = new bool[n]();
        int comp = 0;

        for (int s = 0; s < n; s++) {
            if (visited[s]) continue;
            comp++;
            cout << "Group " << comp << ": ";
            Stack<int> st;
            st.push(s);
            while (!st.empty()) {
                int cur = st.pop();
                if (visited[cur]) continue;
                visited[cur] = true;
                cout << users[cur]->name << " ";
                for (auto* f = users[cur]->friends.head; f; f = f->next)
                    if (!visited[f->val]) st.push(f->val);
            }
            cout << "\n";
        }
        cout << "Total groups: " << comp << "\n";
        delete[] visited;
    }

    // ----- BST / Trie features -----
    void listUsersSorted() const { bst.printSorted(); }

    void autocomplete(const string& prefix) const {
        if (trie.autocomplete(prefix) == 0) cout << "  No matches\n";
    }

    // ----- Bubble Sort (with early exit when already sorted) -----
    static void bubbleSort(HeapItem* arr, int n, bool descending) {
        int passes = 0, swaps = 0;
        for (int i = 0; i < n - 1; i++) {
            bool swapped = false;
            passes++;
            for (int j = 0; j < n - i - 1; j++) {
                bool outOfOrder = descending ? arr[j].score < arr[j + 1].score
                                             : arr[j].score > arr[j + 1].score;
                if (outOfOrder) {
                    HeapItem tmp = arr[j];
                    arr[j] = arr[j + 1];
                    arr[j + 1] = tmp;
                    swapped = true;
                    swaps++;
                }
            }
            if (!swapped) break;  // already sorted
        }
        cout << "(Bubble sort: " << passes << " passes, " << swaps
             << " swaps)\n";
    }

    // Sort all users by number of friends
    void sortUsersByFriends(bool descending) const {
        int n = users.size();
        if (n == 0) { cout << "No users\n"; return; }
        HeapItem* arr = new HeapItem[n];
        for (int i = 0; i < n; i++) arr[i] = HeapItem{users[i]->friends.size(), i};

        bubbleSort(arr, n, descending);
        for (int i = 0; i < n; i++)
            cout << "  " << i + 1 << ". " << users[arr[i].id]->name << " - "
                 << arr[i].score << " friends\n";
        delete[] arr;
    }

    // Sort all posts by number of likes
    void sortPostsByLikes(bool descending) const {
        int n = posts.size();
        if (n == 0) { cout << "No posts yet\n"; return; }
        HeapItem* arr = new HeapItem[n];
        for (int i = 0; i < n; i++) arr[i] = HeapItem{posts[i]->likes.size(), i};

        bubbleSort(arr, n, descending);
        for (int i = 0; i < n; i++) {
            Post* p = posts[arr[i].id];
            cout << "  [#" << p->id << "] " << users[p->author]->name << ": "
                 << p->content << " - " << arr[i].score << " likes\n";
        }
        delete[] arr;
    }

    // ----- Linear Search -----
    // Returns the index of the user, or -1. Counts comparisons made.
    int linearSearchUser(const string& name, int& comparisons) const {
        comparisons = 0;
        for (int i = 0; i < users.size(); i++) {
            comparisons++;
            if (users[i]->name == name) return i;
        }
        return -1;
    }

    void searchUser(const string& name) const {
        int comparisons = 0;
        int pos = linearSearchUser(name, comparisons);
        if (pos == -1) {
            cout << "Not found (" << comparisons << " comparisons)\n";
        } else {
            cout << "Found: " << users[pos]->name << " at position " << pos
                 << " (" << comparisons << " comparisons), friends: "
                 << users[pos]->friends.size() << ", posts: "
                 << users[pos]->posts.size() << "\n";
        }
    }

    // Find all posts whose content contains the keyword (case-sensitive)
    void searchPosts(const string& keyword) const {
        int found = 0, comparisons = 0;
        for (int i = 0; i < posts.size(); i++) {
            comparisons++;
            if (posts[i]->content.find(keyword) != string::npos) {
                printPost(posts[i]);
                found++;
            }
        }
        cout << found << " match(es), " << comparisons << " posts checked\n";
    }

    // ----- Stats -----
    void stats() const {
        int edges = 0;
        for (int i = 0; i < users.size(); i++) edges += users[i]->friends.size();
        edges /= 2;
        double avg = users.empty() ? 0.0 : 2.0 * edges / users.size();
        cout << "Users: " << users.size() << " | Friendships: " << edges
             << " | Posts: " << posts.size() << " | Avg friends: " << avg
             << "\n";
    }

    // ----- Random simulation -----
    void simulate(int steps) {
        int n = users.size();
        if (n < 2) return;

        const char* samplePosts[] = {"Hello world!", "Nice day today",
                                     "Check this out", "Anyone up for coffee?",
                                     "New project started!"};
        const char* sampleComments[] = {"Great!", "Agree", "Haha",
                                        "Interesting"};

        bool old = recording;
        recording = false;  // simulation actions are not undoable
        for (int i = 0; i < steps; i++) {
            int action = rand() % 4;
            const string& u = users[rand() % n]->name;
            if (action == 0) {
                addFriend(u, users[rand() % n]->name);
            } else if (action == 1) {
                createPost(u, samplePosts[rand() % 5]);
            } else if (posts.size() > 0) {
                int pid = rand() % posts.size() + 1;
                if (action == 2) likePost(u, pid);
                else commentPost(u, pid, sampleComments[rand() % 4]);
            }
        }
        recording = old;
    }
};

// ---------------------------------------------------------------------
// Menu / input helpers
// ---------------------------------------------------------------------
string readLine(const string& prompt) {
    cout << prompt;
    string s;
    getline(cin, s);
    return s;
}

int readInt(const string& prompt) {
    string s = readLine(prompt);
    try {
        return stoi(s);
    } catch (...) {
        return -1;
    }
}

void printMenu() {
    cout << "\n======= Social Network Simulator =======\n"
         << " 1. Add user              10. Most popular users\n"
         << " 2. Add friendship        11. Trending posts\n"
         << " 3. Remove friendship     12. Autocomplete username (Trie)\n"
         << " 4. Create post           13. List users sorted (BST)\n"
         << " 5. Like post             14. Friend groups (DFS)\n"
         << " 6. Comment on post       15. Undo last action (Stack)\n"
         << " 7. Show feed             16. Network stats\n"
         << " 8. Suggest friends       17. Run random simulation\n"
         << " 9. Degrees of separation 18. Sort users by friends (Bubble)\n"
         << "                          19. Sort posts by likes (Bubble)\n"
         << "                          20. Search user (Linear Search)\n"
         << "                          21. Search posts by word (Linear)\n"
         << " 0. Exit\n";
}

int main() {
    srand((unsigned)time(nullptr));

    SocialNetwork net;
    const char* initial[] = {"Sara", "Ahmed", "Mona", "Omar", "Nour", "Youssef"};
    for (int i = 0; i < 6; i++) net.addUser(initial[i]);
    net.simulate(60);

    while (true) {
        printMenu();
        int c = readInt("Choose: ");

        if (c == 0) {
            break;
        } else if (c == 1) {
            cout << (net.addUser(readLine("Username: ")) ? "Added\n"
                                                         : "Invalid / exists\n");
        } else if (c == 2) {
            string a = readLine("User A: "), b = readLine("User B: ");
            cout << (net.addFriend(a, b) ? "Friends now\n"
                                         : "Invalid / already friends\n");
        } else if (c == 3) {
            string a = readLine("User A: "), b = readLine("User B: ");
            cout << (net.removeFriend(a, b) ? "Removed\n" : "Invalid / not friends\n");
        } else if (c == 4) {
            string u = readLine("Username: "), t = readLine("Content: ");
            int id = net.createPost(u, t);
            if (id) cout << "Post created with id " << id << "\n";
            else cout << "User not found\n";
        } else if (c == 5) {
            string u = readLine("Username: ");
            int id = readInt("Post id: ");
            cout << (net.likePost(u, id) ? "Liked\n" : "Invalid / already liked\n");
        } else if (c == 6) {
            string u = readLine("Username: ");
            int id = readInt("Post id: ");
            string t = readLine("Comment: ");
            cout << (net.commentPost(u, id, t) ? "Commented\n" : "Invalid\n");
        } else if (c == 7) {
            net.showFeed(readLine("Username: "));
        } else if (c == 8) {
            net.suggestFriends(readLine("Username: "));
        } else if (c == 9) {
            string a = readLine("From: "), b = readLine("To: ");
            net.degreesOfSeparation(a, b);
        } else if (c == 10) {
            net.mostPopular();
        } else if (c == 11) {
            net.showTrending();
        } else if (c == 12) {
            net.autocomplete(readLine("Prefix: "));
        } else if (c == 13) {
            net.listUsersSorted();
        } else if (c == 14) {
            net.connectedComponents();
        } else if (c == 15) {
            net.undo();
        } else if (c == 16) {
            net.stats();
        } else if (c == 17) {
            int steps = readInt("Steps: ");
            if (steps > 0) { net.simulate(steps); cout << "Done\n"; }
            else cout << "Invalid number\n";
        } else if (c == 18) {
            string o = readLine("Order (asc/desc): ");
            net.sortUsersByFriends(o != "asc");
        } else if (c == 19) {
            string o = readLine("Order (asc/desc): ");
            net.sortPostsByLikes(o != "asc");
        } else if (c == 20) {
            net.searchUser(readLine("Username: "));
        } else if (c == 21) {
            net.searchPosts(readLine("Word: "));
        } else {
            cout << "Invalid choice\n";
        }
    }
    return 0;
}
