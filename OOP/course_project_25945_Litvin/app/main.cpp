#include "Models.hpp"
#include "SupportSystem.hpp"

#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

using namespace support;

namespace {

// Тестовые пользователи - клиенты, операторы, руководитель
void seedUsers(SupportSystem& sys) {
    sys.addClient(Client("c1", "Ivan Petrov", ClientTier::Standard));
    sys.addClient(Client("c2", "Acme Corp", ClientTier::Enterprise));

    sys.addAgent(SupportAgent("a1", "Elena Sidorova",
                              {TicketCategory::Technical, TicketCategory::Bug}, 3));
    sys.addAgent(SupportAgent("a2", "Dmitry Volkov",
                              {TicketCategory::Access, TicketCategory::Billing}, 3));

    sys.addSupervisor(Supervisor("s1", "Anna Morozova"));
}

// Основная информация по тикету
void printTicket(const Ticket& t) {
    std::cout << "#" << std::right << std::setw(2) << t.getId()
              << " | " << std::left << std::setw(10) << toString(t.getStatus())
              << " | " << std::setw(9) << toString(t.getCategory())
              << " | " << std::setw(8) << toString(t.getSeverity())
              << " | P=" << std::right << std::setw(5) << std::fixed << std::setprecision(2) << t.getPriority()
              << " | SLA=" << std::setw(3) << t.getSlaDeadlineHour() << "h"
              << " | Agent=" << std::left << std::setw(3) << (t.getAgentId().empty() ? "-" : t.getAgentId())
              << " | " << t.getTitle() << "\n"
              << std::right;
}

// Сводная статистика системы и соблюдение SLA
void printMetrics(const SupportSystem& sys) {
    SystemMetrics m = sys.computeMetrics();
    std::cout << "\n=== Metrics (currentHour=" << sys.getCurrentHour() << "h) ===\n"
              << "Total: " << m.totalTickets
              << " | Open: " << m.openTickets
              << " | Resolved: " << m.resolvedTickets
              << " | Closed: " << m.closedTickets
              << " | Escalated: " << m.escalatedTickets << "\n"
              << "SLA breached: " << m.slaBreachedTickets
              << " | SLA compliance: " << std::fixed << std::setprecision(1)
              << m.slaCompliancePercent << "%"
              << " | Avg resolution: " << m.averageResolutionHours << "h\n";
}

// Демонстрация работы
void runDemo(SupportSystem& sys) {
    if (sys.findTicket(1) == nullptr) {
        int id1 = sys.createTicket("c1", "VPN drops", "Disconnects every 10 min",
                                   TicketCategory::Technical, Severity::Medium);
        int id2 = sys.createTicket("c2", "API 503 error", "Gateway down for all users",
                                   TicketCategory::Bug, Severity::Critical);
        int id3 = sys.createTicket("c1", "DB read access", "Need access for report",
                                   TicketCategory::Access, Severity::Low);

        // Автоматически распределяем их по операторам согласно стратегии SkillAndLoad
        sys.autoAssignTicket(id1, "s1");
        sys.autoAssignTicket(id2, "s1");
        sys.autoAssignTicket(id3, "s1");

        // Отрабатываем критическую заявку #2 до закрытия за 1 час
        sys.changeStatus(id2, TicketStatus::InProgress, "a1", "Investigating");
        sys.advanceTime(1);
        sys.changeStatus(id2, TicketStatus::Resolved, "a1", "Patched gateway");
        sys.changeStatus(id2, TicketStatus::Closed, "c2", "Confirmed");

        // Проматываем время на 15 часов: заявка #1 просрочит SLA (12ч) и эскалируется
        sys.advanceTime(15);
        sys.checkSlaAndEscalate("s1");
    }

    std::cout << "=== Prioritized Open Queue ===\n";
    for (const Ticket& t : sys.getPrioritizedQueue()) {
        printTicket(t);
    }
    printMetrics(sys);
}

// Подробная карточка заявки
void printTicketDetails(const Ticket& t) {
    printTicket(t);
    std::cout << "Description: " << t.getDescription() << "\nComments:\n";
    for (const std::string& c : t.getComments()) {
        std::cout << "  " << c << "\n";
    }
    std::cout << "History:\n";
    for (const std::string& h : t.getHistory()) {
        std::cout << "  " << h << "\n";
    }
}

} // namespace

int main(int argc, char* argv[]) {
    const std::string dbFile = "tickets_db.txt";
    SupportSystem sys;
    seedUsers(sys);
    runDemo(sys);
    
    sys.loadFromFile(dbFile);
    
    sys.saveToFile(dbFile);

    if (argc > 1 && std::string(argv[1]) == "--demo") {
        return 0;
    }

    // Консольное меню
    int choice = -1;
    while (true) {
        std::cout << "\n1. Queue  2. Create  3. AutoAssign  4. ChangeStatus  5. TicketInfo\n"
                  << "6. Advance(+2h)  7. CheckSLA  8. Strategy  9. Metrics  0. Exit\nChoice: ";
        if (!(std::cin >> choice) || choice == 0) {
            break;
        }
        std::cin.ignore(1024, '\n');

        try {
            if (choice == 1) {
                for (const Ticket& t : sys.getPrioritizedQueue()) {
                    printTicket(t);
                }
            } else if (choice == 2) {
                std::string clientId, title, desc;
                int cat = 0, sev = 1;
                std::cout << "Client (c1/c2): "; std::getline(std::cin, clientId);
                std::cout << "Title: "; std::getline(std::cin, title);
                std::cout << "Description: "; std::getline(std::cin, desc);
                std::cout << "Category (0=Tech,1=Access,2=Billing,3=Bug): "; std::cin >> cat;
                std::cout << "Severity (1=Low,2=Med,3=High,4=Crit): "; std::cin >> sev;
                std::cin.ignore(1024, '\n');
                if (cat < 0 || cat > 3 || sev < 1 || sev > 4) {
                    throw std::invalid_argument("Invalid category or severity");
                }
                int id = sys.createTicket(clientId, title, desc,
                                          static_cast<TicketCategory>(cat),
                                          static_cast<Severity>(sev));
                std::cout << "Created ticket #" << id << "\n";
            } else if (choice == 3) {
                int id = 0;
                std::cout << "Ticket ID: "; std::cin >> id;
                std::cin.ignore(1024, '\n');
                std::cout << (sys.autoAssignTicket(id, "s1") ? "Assigned\n" : "No free agent\n");
            } else if (choice == 4) {
                int id = 0, st = 2;
                std::string actorId, note;
                std::cout << "Ticket ID: "; std::cin >> id;
                std::cout << "Status (2=InProgress,3=Resolved,4=Closed,5=Escalated): "; std::cin >> st;
                std::cin.ignore(1024, '\n');
                std::cout << "Actor ID (a1/a2/c1/c2/s1): "; std::getline(std::cin, actorId);
                std::cout << "Note: "; std::getline(std::cin, note);
                if (st < 2 || st > 5) {
                    throw std::invalid_argument("Invalid status choice");
                }
                sys.changeStatus(id, static_cast<TicketStatus>(st), actorId, note);
                std::cout << "Status updated.\n";
            } else if (choice == 5) {
                int id = 0;
                std::cout << "Ticket ID: "; std::cin >> id;
                std::cin.ignore(1024, '\n');
                const Ticket* t = sys.findTicket(id);
                if (t == nullptr) {
                    std::cout << "Ticket not found.\n";
                } else {
                    printTicketDetails(*t);
                }
            } else if (choice == 6) {
                sys.advanceTime(2);
                std::cout << "Current hour: " << sys.getCurrentHour() << "h\n";
            } else if (choice == 7) {
                auto esc = sys.checkSlaAndEscalate("s1");
                std::cout << "Escalated: " << esc.size() << "\n";
            } else if (choice == 8) {
                int s = 1;
                std::cout << "1=SkillAndLoad, 2=LeastLoad: "; std::cin >> s;
                std::cin.ignore(1024, '\n');
                if (s == 2) sys.useLeastLoadStrategy();
                else sys.useSkillAndLoadStrategy();
                std::cout << "Active strategy: " << sys.currentStrategyName() << "\n";
            } else if (choice == 9) {
                printMetrics(sys);
            }
            sys.saveToFile(dbFile);
        } catch (const std::exception& ex) {
            std::cout << "Error: " << ex.what() << "\n";
        }
    }

    return 0;
}
