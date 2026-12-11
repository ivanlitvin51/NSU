#pragma once

#include "Models.hpp"
#include "Strategy.hpp"

#include <string>
#include <vector>

namespace support {

// Сводная статистика по работе службы поддержки
struct SystemMetrics {
    int totalTickets = 0;
    int openTickets = 0;
    int resolvedTickets = 0;
    int closedTickets = 0;
    int escalatedTickets = 0;
    int slaBreachedTickets = 0;
    double slaCompliancePercent = 100.0;
    double averageResolutionHours = 0.0;
};


// Основной класс системы поддержки, управляющий пользователями и тикетами
class SupportSystem {
public:
    SupportSystem();

    // Регистрация участников системы
    void addClient(const Client& client);
    void addAgent(const SupportAgent& agent);
    void addSupervisor(const Supervisor& supervisor);

    // Поиск пользователя по ID
    const User* findUser(const std::string& userId) const;
    const std::vector<SupportAgent>& getAgents() const { return agents_; }

    // Переключение стратегии маршрутизации на лету
    void useSkillAndLoadStrategy() { strategy_ = &skillStrategy_; }
    void useLeastLoadStrategy() { strategy_ = &leastLoadStrategy_; }
    std::string currentStrategyName() const { return strategy_->name(); }

    int getCurrentHour() const { return currentHour_; }

    // Основные операции с заявками
    int createTicket(const std::string& clientId,
    const std::string& title,
    const std::string& description,
    TicketCategory category,
    Severity severity);

    void assignTicket(int ticketId, const std::string& agentId, const std::string& actorId);
    bool autoAssignTicket(int ticketId, const std::string& actorId);

    void changeStatus(int ticketId,
    TicketStatus nextStatus,
    const std::string& actorId,
    const std::string& note = "");
    
    void addComment(int ticketId, const std::string& authorId, const std::string& text);

    void advanceTime(int hours);
    std::vector<int> checkSlaAndEscalate(const std::string& supervisorId);

    // Поиск, сортированная очередь и аналитика
    const Ticket* findTicket(int ticketId) const;
    std::vector<Ticket> getPrioritizedQueue() const;
    std::vector<Ticket> searchByText(const std::string& query) const;
    int countAgentActiveTickets(const std::string& agentId) const;
    SystemMetrics computeMetrics() const;

    // Сохранение и загрузка заявок в текстовый файл
    void saveToFile(const std::string& filePath) const;
    void loadFromFile(const std::string& filePath);

private:
    // Расчёт приоритета тикета
    static double calculatePriority(Severity severity,
                                    ClientTier tier,
                                    TicketStatus status,
                                    int waitHours);
    // Расчёт нормативного срока SLA в часах
    static int calculateSlaHours(Severity severity, ClientTier tier);

    Ticket& requireTicket(int ticketId);
    const User& requireUser(const std::string& userId) const;

    std::vector<Client> clients_;
    std::vector<SupportAgent> agents_;
    std::vector<Supervisor> supervisors_;
    std::vector<Ticket> tickets_;

    int currentHour_ = 0;  // Модельные часы от старта системы
    int nextTicketId_ = 1; // Счётчик для автоинкремента ID заявок

    // Текущая стратегия назначения
    SkillAndLoadStrategy skillStrategy_;
    LeastLoadStrategy leastLoadStrategy_;
    AssignmentStrategy* strategy_;
};

} // namespace support
