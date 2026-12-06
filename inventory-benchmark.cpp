#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <chrono>
#include <random>
#include <algorithm>
#include <numeric>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <limits>
#include <stdexcept>

using namespace std;
using Clock = std::chrono::steady_clock;

struct Product {
    int product_id;
    string sku;
    string name;
    double unit_price;
    int quantity;
};

// Estimacion: solo cuenta strings que no caben en SSO (15 chars en libstdc++).
static size_t heapBytes(const string& s) {
    return s.capacity() > 15 ? s.capacity() + 1 : 0;
}

// Arreglo dinamico (capacidad base 16, crecimiento 2x)

class DynamicArrayInventory {
private:
    Product* data;
    size_t current_size;
    size_t current_capacity;
    size_t resize_count;
    double max_resize_ms;

    void resize(size_t new_capacity) {
        auto t1 = Clock::now();
        Product* new_data = new Product[new_capacity];
        for (size_t i = 0; i < current_size; ++i) {
            new_data[i] = std::move(data[i]);
        }
        delete[] data;
        data = new_data;
        current_capacity = new_capacity;
        resize_count++;
        auto t2 = Clock::now();
        max_resize_ms = max(max_resize_ms, chrono::duration<double, milli>(t2 - t1).count());
    }

public:
    DynamicArrayInventory(size_t initial_capacity = 16)
        : data(new Product[initial_capacity]), current_size(0),
          current_capacity(initial_capacity), resize_count(0), max_resize_ms(0.0) {}

    ~DynamicArrayInventory() { delete[] data; }

    DynamicArrayInventory(const DynamicArrayInventory&) = delete;
    DynamicArrayInventory& operator=(const DynamicArrayInventory&) = delete;

    void clear(size_t initial_capacity = 16) {
        delete[] data;
        current_size = 0;
        current_capacity = initial_capacity;
        resize_count = 0;
        max_resize_ms = 0.0;
        data = new Product[current_capacity];
    }

    void append(const Product& item) {
        if (current_size == current_capacity) {
            resize(current_capacity * 2);
        }
        data[current_size++] = item;
    }

    Product& getByIndex(size_t index) {
        if (index >= current_size) throw out_of_range("Index out of bounds in DynamicArray");
        return data[index];
    }

    const Product& getByIndex(size_t index) const {
        if (index >= current_size) throw out_of_range("Index out of bounds in DynamicArray");
        return data[index];
    }

    void removeAt(size_t index) {
        if (index >= current_size) throw out_of_range("Index out of bounds in DynamicArray");
        for (size_t i = index; i + 1 < current_size; ++i) {
            data[i] = std::move(data[i + 1]);
        }
        current_size--;
    }

    size_t size() const { return current_size; }
    size_t capacity() const { return current_capacity; }
    size_t getResizeCount() const { return resize_count; }
    double getMaxResizeMs() const { return max_resize_ms; }

    size_t memoryFootprintBytes() const {
        size_t total = sizeof(*this) + current_capacity * sizeof(Product);
        for (size_t i = 0; i < current_size; ++i) {
            total += heapBytes(data[i].sku) + heapBytes(data[i].name);
        }
        return total;
    }
};

// Lista doblemente enlazada (head/tail, recorrido desde el extremo mas cercano)

class DoublyLinkedListInventory {
private:
    struct Node {
        Product record;
        Node* prev;
        Node* next;
        Node(const Product& p) : record(p), prev(nullptr), next(nullptr) {}
    };

    Node* head;
    Node* tail;
    size_t current_size;

    Node* getNodeAt(size_t index) const {
        if (index >= current_size) throw out_of_range("Index out of bounds in DoublyLinkedList");
        if (index < current_size / 2) {
            Node* curr = head;
            for (size_t i = 0; i < index; ++i) curr = curr->next;
            return curr;
        }
        Node* curr = tail;
        for (size_t i = current_size - 1; i > index; --i) curr = curr->prev;
        return curr;
    }

public:
    DoublyLinkedListInventory() : head(nullptr), tail(nullptr), current_size(0) {}
    ~DoublyLinkedListInventory() { clear(); }

    DoublyLinkedListInventory(const DoublyLinkedListInventory&) = delete;
    DoublyLinkedListInventory& operator=(const DoublyLinkedListInventory&) = delete;

    void clear() {
        Node* curr = head;
        while (curr != nullptr) {
            Node* next_node = curr->next;
            delete curr;
            curr = next_node;
        }
        head = tail = nullptr;
        current_size = 0;
    }

    void append(const Product& item) {
        Node* new_node = new Node(item);
        if (tail == nullptr) {
            head = tail = new_node;
        } else {
            tail->next = new_node;
            new_node->prev = tail;
            tail = new_node;
        }
        current_size++;
    }

    Product& getByIndex(size_t index) { return getNodeAt(index)->record; }
    const Product& getByIndex(size_t index) const { return getNodeAt(index)->record; }

    void removeAt(size_t index) {
        Node* target = getNodeAt(index);
        if (target->prev != nullptr) target->prev->next = target->next;
        else head = target->next;
        if (target->next != nullptr) target->next->prev = target->prev;
        else tail = target->prev;
        delete target;
        current_size--;
    }

    size_t size() const { return current_size; }

    size_t memoryFootprintBytes() const {
        size_t total = sizeof(*this);
        for (Node* curr = head; curr != nullptr; curr = curr->next) {
            total += sizeof(Node) + heapBytes(curr->record.sku) + heapBytes(curr->record.name);
        }
        return total;
    }
};

// Persistencia en archivo plano y dataset determinista

class InventoryPersistence {
public:
    static vector<Product> generateDeterministicDataset(size_t count, unsigned int seed = 42) {
        vector<Product> dataset;
        dataset.reserve(count);
        mt19937 rng(seed);
        uniform_real_distribution<double> price_dist(5.0, 500.0);
        uniform_int_distribution<int> qty_dist(1, 250);

        for (size_t i = 0; i < count; ++i) {
            Product p;
            p.product_id = static_cast<int>(i + 1);
            p.sku = "SKU-" + to_string(100000 + i);
            p.name = "Warehouse_Item_" + to_string(i + 1);
            p.unit_price = round(price_dist(rng) * 100.0) / 100.0;
            p.quantity = qty_dist(rng);
            dataset.push_back(p);
        }
        return dataset;
    }

    static double saveDynamicArrayToFile(const DynamicArrayInventory& arr, const string& filename) {
        auto start = Clock::now();
        ofstream out(filename);
        if (!out.is_open()) throw runtime_error("Cannot open file for writing: " + filename);

        out << "product_id|sku|name|unit_price|quantity\n";
        for (size_t i = 0; i < arr.size(); ++i) {
            const Product& p = arr.getByIndex(i);
            out << p.product_id << "|" << p.sku << "|" << p.name << "|"
                << fixed << setprecision(2) << p.unit_price << "|" << p.quantity << "\n";
        }
        out.close();
        auto end = Clock::now();
        return chrono::duration<double, milli>(end - start).count();
    }

    static double loadFromFileToDataset(const string& filename, vector<Product>& out_records) {
        auto start = Clock::now();
        ifstream in(filename);
        if (!in.is_open()) throw runtime_error("Cannot open file for reading: " + filename);

        out_records.clear();
        string line;
        getline(in, line);

        while (getline(in, line)) {
            if (line.empty()) continue;
            stringstream ss(line);
            string token;
            Product p;

            getline(ss, token, '|'); p.product_id = stoi(token);
            getline(ss, p.sku, '|');
            getline(ss, p.name, '|');
            getline(ss, token, '|'); p.unit_price = stod(token);
            getline(ss, token, '|'); p.quantity = stoi(token);

            out_records.push_back(p);
        }
        in.close();
        auto end = Clock::now();
        return chrono::duration<double, milli>(end - start).count();
    }
};

// Estadisticas y benchmarks

struct Stats {
    double mean;
    double std_dev;
    double median;
    double p95;
};

Stats computeStats(vector<double> samples) {
    sort(samples.begin(), samples.end());
    size_t n = samples.size();
    double mean = accumulate(samples.begin(), samples.end(), 0.0) / n;

    double sq_sum = 0.0;
    for (double x : samples) sq_sum += (x - mean) * (x - mean);
    double std_dev = (n > 1) ? sqrt(sq_sum / (n - 1)) : 0.0;
    double median = (n % 2 == 0) ? (samples[n / 2 - 1] + samples[n / 2]) / 2.0 : samples[n / 2];
    size_t p95_idx = static_cast<size_t>(ceil(0.95 * n)) - 1;
    if (p95_idx >= n) p95_idx = n - 1;

    return {mean, std_dev, median, samples[p95_idx]};
}

// El acumulado se vuelca aqui fuera del cronometro para que el compilador no elimine las lecturas.
volatile long long sink = 0;

template <typename Container>
void fill(Container& c, const vector<Product>& data) {
    for (const auto& p : data) c.append(p);
}

// Los indices cambian en cada consulta para evitar que el compilador saque la lectura del bucle.
template <typename Container, typename IndexFn>
double timeLookups(const Container& c, size_t queries, IndexFn idx) {
    long long acc = 0;
    auto t1 = Clock::now();
    for (size_t q = 0; q < queries; ++q) acc += c.getByIndex(idx(q)).quantity;
    auto t2 = Clock::now();
    sink = acc;
    return chrono::duration<double, micro>(t2 - t1).count();
}

// Se hacen varias eliminaciones por medicion y se reporta ns por operacion (una sola quedaria bajo el ruido del reloj).
template <typename Container, typename PosFn>
double timeDeletes(Container& c, size_t ops, PosFn pos) {
    auto t1 = Clock::now();
    for (size_t k = 0; k < ops; ++k) c.removeAt(pos(c.size()));
    auto t2 = Clock::now();
    return chrono::duration<double, nano>(t2 - t1).count() / static_cast<double>(ops);
}

void writeRow(ofstream& csv, size_t N, const string& suite, const string& structure,
              const string& unit, const Stats& s) {
    csv << N << "," << suite << "," << structure << "," << unit << ","
        << s.mean << "," << s.std_dev << "," << s.median << "," << s.p95 << "\n";
}

void runAllBenchmarks() {
    const vector<size_t> scales = {1000, 10000, 50000, 100000};
    const int WARMUP_CYCLES = 3;
    const int MEASURED_CYCLES = 30;
    const size_t LOOKUP_QUERIES = 1000;
    const size_t DELETE_OPS = 100;

    ofstream csv("benchmark_results.csv");
    ofstream extra("memory_io_results.csv");
    csv << fixed << setprecision(4);
    extra << fixed << setprecision(4);
    csv << "Scale,Suite,Structure,Metric_Unit,Mean,StdDev,Median,P95\n";
    extra << "Scale,Metric,Structure,Value,Unit\n";

    cout << "BENCHMARK: DYNAMIC ARRAY vs DOUBLY LINKED LIST (INVENTORY SYSTEM)\n\n";

    for (size_t N : scales) {
        cout << ">>> N = " << N << " registros...\n";

        // Persistencia: se valida el ciclo guardar/recargar y se mide aparte de las suites.
        vector<Product> raw_data = InventoryPersistence::generateDeterministicDataset(N, 42);
        {
            DynamicArrayInventory temp_arr;
            fill(temp_arr, raw_data);
            double save_ms = InventoryPersistence::saveDynamicArrayToFile(temp_arr, "catalog_temp.txt");
            vector<Product> reloaded;
            double load_ms = InventoryPersistence::loadFromFileToDataset("catalog_temp.txt", reloaded);
            if (reloaded.size() != N) throw runtime_error("Persistence round-trip lost records");
            raw_data = std::move(reloaded);
            extra << N << ",Persistence_Save,File," << save_ms << ",ms\n";
            extra << N << ",Persistence_Load,File," << load_ms << ",ms\n";
        }
        remove("catalog_temp.txt");

        // ---- Suite A: insercion masiva (ms) + pico de reasignacion del arreglo ----
        vector<double> arr_ins, dll_ins, arr_spike;
        for (int c = 0; c < WARMUP_CYCLES + MEASURED_CYCLES; ++c) {
            DynamicArrayInventory arr;
            auto t1 = Clock::now();
            for (size_t i = 0; i < N; ++i) arr.append(raw_data[i]);
            auto t2 = Clock::now();

            DoublyLinkedListInventory dll;
            auto t3 = Clock::now();
            for (size_t i = 0; i < N; ++i) dll.append(raw_data[i]);
            auto t4 = Clock::now();

            if (c >= WARMUP_CYCLES) {
                arr_ins.push_back(chrono::duration<double, milli>(t2 - t1).count());
                dll_ins.push_back(chrono::duration<double, milli>(t4 - t3).count());
                arr_spike.push_back(arr.getMaxResizeMs());
            }
        }
        writeRow(csv, N, "SuiteA_BulkInsert", "DynamicArray", "ms", computeStats(arr_ins));
        writeRow(csv, N, "SuiteA_BulkInsert", "DoublyLinkedList", "ms", computeStats(dll_ins));
        writeRow(csv, N, "SuiteA_MaxResizeSpike", "DynamicArray", "ms", computeStats(arr_spike));

        // ---- Suite B: consulta por indice (us por 1000 consultas), mismas posiciones en ambas estructuras ----
        DynamicArrayInventory arr_lookup;
        DoublyLinkedListInventory dll_lookup;
        fill(arr_lookup, raw_data);
        fill(dll_lookup, raw_data);

        extra << N << ",Memory_Footprint,DynamicArray,"
              << arr_lookup.memoryFootprintBytes() / (1024.0 * 1024.0) << ",MB\n";
        extra << N << ",Memory_Footprint,DoublyLinkedList,"
              << dll_lookup.memoryFootprintBytes() / (1024.0 * 1024.0) << ",MB\n";
        extra << N << ",Resize_Count,DynamicArray," << arr_lookup.getResizeCount() << ",count\n";

        mt19937 idx_rng(12345);
        uniform_int_distribution<size_t> idx_dist(0, N - 1);
        vector<size_t> rnd(LOOKUP_QUERIES);
        for (auto& v : rnd) v = idx_dist(idx_rng);

        auto front = [](size_t q) { return q % 8; };
        auto mid = [N](size_t q) { return N / 2 + (q % 8); };
        auto random = [&rnd](size_t q) { return rnd[q]; };

        vector<double> a_f, a_m, a_r, d_f, d_m, d_r;
        for (int c = 0; c < WARMUP_CYCLES + MEASURED_CYCLES; ++c) {
            double af = timeLookups(arr_lookup, LOOKUP_QUERIES, front);
            double am = timeLookups(arr_lookup, LOOKUP_QUERIES, mid);
            double ar = timeLookups(arr_lookup, LOOKUP_QUERIES, random);
            double df = timeLookups(dll_lookup, LOOKUP_QUERIES, front);
            double dm = timeLookups(dll_lookup, LOOKUP_QUERIES, mid);
            double dr = timeLookups(dll_lookup, LOOKUP_QUERIES, random);
            if (c >= WARMUP_CYCLES) {
                a_f.push_back(af); a_m.push_back(am); a_r.push_back(ar);
                d_f.push_back(df); d_m.push_back(dm); d_r.push_back(dr);
            }
        }
        const string U = "us_per_1000_queries";
        writeRow(csv, N, "SuiteB_Lookup_Front", "DynamicArray", U, computeStats(a_f));
        writeRow(csv, N, "SuiteB_Lookup_Front", "DoublyLinkedList", U, computeStats(d_f));
        writeRow(csv, N, "SuiteB_Lookup_Mid", "DynamicArray", U, computeStats(a_m));
        writeRow(csv, N, "SuiteB_Lookup_Mid", "DoublyLinkedList", U, computeStats(d_m));
        writeRow(csv, N, "SuiteB_Lookup_Random", "DynamicArray", U, computeStats(a_r));
        writeRow(csv, N, "SuiteB_Lookup_Random", "DoublyLinkedList", U, computeStats(d_r));

        // ---- Suite C: eliminacion inicial e intermedia (ns por operacion) ----
        auto posFront = [](size_t) { return static_cast<size_t>(0); };
        auto posMid = [](size_t s) { return s / 2; };

        vector<double> a0, d0, am2, dm2;
        for (int c = 0; c < WARMUP_CYCLES + MEASURED_CYCLES; ++c) {
            DynamicArrayInventory arr_f, arr_m;
            DoublyLinkedListInventory dll_f, dll_m;
            fill(arr_f, raw_data); fill(dll_f, raw_data);
            fill(arr_m, raw_data); fill(dll_m, raw_data);

            double t_af = timeDeletes(arr_f, DELETE_OPS, posFront);
            double t_df = timeDeletes(dll_f, DELETE_OPS, posFront);
            double t_am = timeDeletes(arr_m, DELETE_OPS, posMid);
            double t_dm = timeDeletes(dll_m, DELETE_OPS, posMid);

            if (c >= WARMUP_CYCLES) {
                a0.push_back(t_af); d0.push_back(t_df);
                am2.push_back(t_am); dm2.push_back(t_dm);
            }
        }
        const string D = "ns_per_op";
        writeRow(csv, N, "SuiteC_Delete_Index0", "DynamicArray", D, computeStats(a0));
        writeRow(csv, N, "SuiteC_Delete_Index0", "DoublyLinkedList", D, computeStats(d0));
        writeRow(csv, N, "SuiteC_Delete_Mid", "DynamicArray", D, computeStats(am2));
        writeRow(csv, N, "SuiteC_Delete_Mid", "DoublyLinkedList", D, computeStats(dm2));

        cout << "    Completado N = " << N << "\n";
    }

    cout << "\n[OK] Resultados en 'benchmark_results.csv' y 'memory_io_results.csv'.\n";
}

// Prototipo interactivo

template <typename T>
bool readValue(T& value) {
    if (cin >> value) return true;
    if (cin.eof()) return false;
    cin.clear();
    cin.ignore(numeric_limits<streamsize>::max(), '\n');
    return false;
}

// El separador | en un campo corromperia el archivo plano al recargarlo.
void sanitize(string& s) {
    replace(s.begin(), s.end(), '|', '_');
}

void runInteractiveInventoryDemo() {
    DynamicArrayInventory arr_inv;
    DoublyLinkedListInventory dll_inv;
    auto ask = [](const char* msg, auto& v) { cout << msg; return readValue(v); };

    while (true) {
        cout << "\n--- PROTOTIPO DE INVENTARIO (ARRAY DINAMICO + LISTA DOBLE) ---\n"
             << "1. Agregar producto\n"
             << "2. Consultar producto por indice\n"
             << "3. Eliminar producto por indice\n"
             << "4. Guardar inventario (inventario.txt)\n"
             << "5. Cargar inventario (inventario.txt)\n"
             << "6. Mostrar resumen\n"
             << "0. Volver\n";

        int option;
        if (!ask("Opcion: ", option)) {
            if (cin.eof()) return;
            cout << "Entrada invalida.\n";
            continue;
        }
        if (option == 0) return;

        if (option == 1) {
            Product p;
            bool ok = ask("ID (entero): ", p.product_id) && ask("SKU: ", p.sku) &&
                      ask("Nombre (sin espacios): ", p.name) && ask("Precio unitario: ", p.unit_price) &&
                      ask("Cantidad en stock: ", p.quantity);
            if (!ok) {
                if (cin.eof()) return;
                cout << "Entrada invalida, producto no agregado.\n";
                continue;
            }
            sanitize(p.sku);
            sanitize(p.name);
            arr_inv.append(p);
            dll_inv.append(p);
            cout << "Producto agregado a ambas estructuras.\n";
        } else if (option == 2) {
            size_t idx;
            if (!ask("Indice a consultar: ", idx)) {
                if (cin.eof()) return;
                cout << "Entrada invalida.\n";
                continue;
            }
            try {
                const Product& a = arr_inv.getByIndex(idx);
                const Product& l = dll_inv.getByIndex(idx);
                cout << "Array -> [" << a.product_id << "] " << a.sku << " | " << a.name
                     << " | $" << a.unit_price << " | Stock: " << a.quantity << "\n";
                cout << "Lista -> [" << l.product_id << "] " << l.sku << " | " << l.name
                     << " | $" << l.unit_price << " | Stock: " << l.quantity << "\n";
            } catch (const exception& e) {
                cout << "Error: " << e.what() << "\n";
            }
        } else if (option == 3) {
            size_t idx;
            if (!ask("Indice a eliminar: ", idx)) {
                if (cin.eof()) return;
                cout << "Entrada invalida.\n";
                continue;
            }
            try {
                arr_inv.removeAt(idx);
                dll_inv.removeAt(idx);
                cout << "Producto eliminado de ambas estructuras.\n";
            } catch (const exception& e) {
                cout << "Error: " << e.what() << "\n";
            }
        } else if (option == 4) {
            try {
                double ms = InventoryPersistence::saveDynamicArrayToFile(arr_inv, "inventario.txt");
                cout << "Guardado en 'inventario.txt' en " << ms << " ms.\n";
            } catch (const exception& e) {
                cout << "Error: " << e.what() << "\n";
            }
        } else if (option == 5) {
            vector<Product> loaded;
            try {
                double ms = InventoryPersistence::loadFromFileToDataset("inventario.txt", loaded);
                arr_inv.clear();
                dll_inv.clear();
                fill(arr_inv, loaded);
                fill(dll_inv, loaded);
                cout << "Cargados " << loaded.size() << " registros en " << ms << " ms.\n";
            } catch (const exception& e) {
                cout << "Error: " << e.what() << "\n";
            }
        } else if (option == 6) {
            cout << "Array Dinamico: " << arr_inv.size() << " registros (capacidad "
                 << arr_inv.capacity() << ")\n";
            cout << "Lista Doble:    " << dll_inv.size() << " registros\n";
        }
    }
}

int main() {
    while (true) {
        cout << "\n========================================\n"
             << "           SISTEMA DE INVENTARIO         \n"
             << "========================================\n"
             << "1. Ejecutar benchmarks completos (genera CSV para el articulo)\n"
             << "2. Modo prototipo interactivo\n"
             << "0. Salir\n"
             << "Seleccione una opcion: ";

        int mode;
        if (!readValue(mode)) {
            if (cin.eof()) return 0;
            cout << "Entrada invalida.\n";
            continue;
        }
        if (mode == 0) return 0;
        if (mode == 1) runAllBenchmarks();
        else if (mode == 2) runInteractiveInventoryDemo();
    }
}