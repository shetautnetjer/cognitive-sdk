#include "adi/receipt_delta.hpp"

#include <iostream>
#include <limits>

namespace {
using adi::replay::ReceiptMirror;
const std::string a(64, 'a'), b(64, 'b');
// Independent Python hashlib vectors over the canonical full state.
const std::string h1 = "e4e4ac6e8ef4c5f9c9b46b0bfb82310055acb7f61f8551758a1052e93bd96000";
const std::string h5 = "28f83b69879920c5612984fd28d2a27ffdf7dce02bb881a1a1198735d838678b";
const std::string h6 = "d854de201853c67d5976aa5646b643d5f2b5a3993a675270633554c0e37ebf0a";
const std::string h7 = "2f206c75487236adeeffe0120e5b485a60596a8fda4713db81d72bf8ed822e5f";
const std::string last = "426b638c53920f32e0c5815eb4cb87ebff45cfca9e37025072593fda0a2a1f4c";

void check(bool ok) {
    if (!ok) throw std::runtime_error("unexpected receipt state");
}

template<class Mirror>
void reject(Mirror& mirror, const std::string& wire, std::uint64_t epoch,
            const std::string& root, const std::string& scope = "Repo_1") {
    const auto prior = mirror.receipts();
    const auto previous = mirror.root();
    try {
        mirror.apply(wire, scope, epoch, root);
    } catch (const std::invalid_argument&) {
        check(mirror.receipts() == prior && mirror.root() == previous);
        return;
    }
    throw std::runtime_error("accepted invalid delta");
}
} // namespace

int main() {
    ReceiptMirror m;
    check(m.root() == "-" && m.receipts().empty());
    const auto initial = "ptah33 Repo_1 1 - " + h1 + " 2\nput A " + a + "\nput z " + b + "\nend\n";
    // Independent hashlib roots over the same table with a different wire tag.
    adi::replay::ComponentMirror component;
    const std::string c1 = "447afb485e9ccc44256d3c1216628044125775ce316a62cfafa46e439504d9f6";
    const std::string c2 = "079f607a397095f0d91507697385bfe1fadc5d467be775182687183f7ee7c95c";
    const auto first = "ptah36 Repo_1 1 - " + c1 + " 2\nput A " + a + "\nput z " + b + "\nend\n";
    const auto second = "ptah36 Repo_1 2 " + c1 + " " + c2 + " 1\ndrop z\nend\n";
    reject(m, first, 1, c1);
    reject(component, initial, 1, h1);
    reject(component, first, 1, h1);
    component.apply(first, "Repo_1", 1, c1);
    reject(component, second + "x", 2, c2);
    reject(component, second, 2, b);
    component.apply(second, "Repo_1", 2, c2);
    check(component.receipts().size() == 1 && component.root() == c2);
    reject(component, second, 2, c2);
    reject(m, initial, 1, b);
    reject(m, initial, 2, h1);
    reject(m, initial, 1, h1, "Other");
    reject(m, "ptah33 Repo_1 0 - " + h1 + " 0\nend\n", 0, h1);
    m.apply(initial, "Repo_1", 1, h1);
    check(m.root() == h1 && m.receipts().at("A") == a && m.receipts().at("z") == b);
    reject(m, initial, 1, h1);
    reject(m, "ptah33 Repo_1 1 " + h1 + " " + h1 + " 0\nend\n", 1, h1);

    const auto start = "ptah33 Repo_1 5 " + h1 + " " + h5 + " ";
    const auto change = "put A " + b + "\n";
    const auto add = "put B " + a + "\n";
    const auto remove = std::string("drop z\n");
    const auto body = change + add + remove + "end\n";
    const auto valid = start + "3\n" + body;
    reject(m, "ptah33 Repo_1 5 - " + h5 + " 3\n" + body, 5, h5);
    reject(m, "ptah33 Repo_1 05 " + h1 + " " + h5 + " 3\n" + body, 5, h5);
    reject(m, start + "03\n" + body, 5, h5);
    reject(m, start + " 3\n" + body, 5, h5);
    reject(m, start + "3\r\n" + body, 5, h5);
    reject(m, start + "4\n" + change + body, 5, h5);
    reject(m, start + "3\n" + add + change + remove + "end\n", 5, h5);
    reject(m, start + "4\n" + change + add + "drop X\n" + remove + "end\n", 5, h5);
    reject(m, start + "2\n" + change + remove + "end\n", 5, h5);
    reject(m, start + "3\n" + change + "put B " + b + "\n" + remove + "end\n", 5, h5);
    reject(m, valid.substr(0, valid.size() - 1), 5, h5);
    reject(m, valid + '\0', 5, h5);
    reject(m, valid + "end\n", 5, h5);
    // Simulate a well-formed replacement with a self-consistent forged root.
    // The independently pinned target must still win, and retry must succeed.
    const auto alternate = adi::Sha256::hash_hex("ptah33 Repo_1 5\nA " + b + "\nB " + b + "\n");
    const auto forged = "ptah33 Repo_1 5 " + h1 + " " + alternate + " 3\n" +
                        change + "put B " + b + "\n" + remove + "end\n";
    reject(m, forged, 5, h5);
    m.apply(valid, "Repo_1", 5, h5);
    check(m.receipts().size() == 2 && !m.receipts().contains("z"));
    const auto next = "ptah33 Repo_1 6 " + h5 + " " + h6 + " ";
    reject(m, next + "1\n" + add + "end\n", 6, h6);
    m.apply(next + "0\nend\n", "Repo_1", 6, h6);
    check(m.root() == h6 && m.receipts().at("B") == a);
    const std::string other = "daa951de5c3a839aa59006ab25e9a272732d30d3aa9d359b70bce722d2eb59d6";
    const std::string drops = " 2\ndrop A\ndrop B\nend\n";
    reject(m, "ptah33 Other 7 " + h6 + " " + other + drops, 7, other, "Other");
    m.apply("ptah33 Repo_1 7 " + h6 + " " + h7 + drops, "Repo_1", 7, h7);
    check(m.receipts().empty());
    const auto max_epoch = std::numeric_limits<std::uint64_t>::max();
    const auto tail = " " + h7 + " " + last + " 0\nend\n";
    reject(m, "ptah33 Repo_1 18446744073709551616" + tail, max_epoch, last);
    m.apply("ptah33 Repo_1 18446744073709551615" + tail, "Repo_1", max_epoch, last);
    check(m.root() == last);
    // Independent hashlib fixture at the active-map and operation-count limit.
    ReceiptMirror cap;
    const std::string cap1="afc7873e1bf623382b1899e4db3d8877f999686bf9598df887c4b6538ce42963";
    const std::string cap2="f1a04d5080f767c28648fbafe0f447c0ad3da47df3425434500e179bf206dde8";
    reject(cap, std::string(256+134*100000+1,'x'), 1, cap1);
    reject(cap, "ptah33 Repo_1 1 - " + cap1 + " 100001\nend\n", 1, cap1);
    std::string big = "ptah33 Repo_1 1 - " + cap1 + " 100000\n";
    for (unsigned i=0; i<100000; ++i) {
        big += "put id" + std::to_string(1000000+i).substr(1) + " " + a + "\n";
    }
    big += "end\n";
    cap.apply(big,"Repo_1",1,cap1);
    check(cap.receipts().size()==100000 && cap.root()==cap1);
    reject(cap,"ptah33 Repo_1 2 "+cap1+" "+b+" 1\nput id100000 "+a+"\nend\n",2,b);
    cap.apply("ptah33 Repo_1 2 "+cap1+" "+cap2+" 2\ndrop id000000\nput id100000 "+a+"\nend\n",
              "Repo_1",2,cap2);
    check(cap.root()==cap2 && cap.receipts().size()==100000 && cap.receipts().contains("id100000"));
    ReceiptMirror malformed;
    reject(malformed,"ptah33 Repo_1 1 - "+h1+" 2\nput A "+a+"\ndrop A\nend\n",1,h1);
    reject(malformed,"ptah33 Repo_1 1 - "+h1+" 1\nput bad-id "+a+"\nend\n",1,h1);
    reject(malformed,"ptah33 Repo_1 1 - "+h1+" 1\nput A "+std::string(64,'G')+"\nend\n",1,h1);
    std::cout << "PTAH-33 canonical receipt replay and rejection controls passed\n";
}
