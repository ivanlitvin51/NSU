#pragma once

#include <string>
#include <vector>

namespace support {

// Роль участника
enum class UserRole {
    Client, // Клиент
    Agent, // Оператор
    Supervisor // Руководитель
};

// Тарифный план клиента
enum class ClientTier {
    Standard = 1,
    Business = 2,
    Enterprise = 3
};

// Категория обращения
enum class TicketCategory {
    Technical, // Техническая неисправность
    Access, // Запрос прав доступа
    Billing, // Вопрос по оплате и счетам
    Bug // Ошибка в программе
};

// Уровень критичности проблемы
enum class Severity {
    Low = 1,
    Medium = 2,
    High = 3,
    Critical = 4
};

// Конечный автомат тикета
enum class TicketStatus {
    New, // Новое
    Assigned, // Назначено оператору
    InProgress, // В работе у оператора
    Resolved, // Решено и ожидает подтверждения закрытия
    Closed, // Закрыто
    Escalated // Эскалировано из-за срочности или нарушения SLA
};

// Преобразование перечислений в читаемые строки для вывода в CLI и логи
std::string toString(UserRole role);
std::string toString(ClientTier tier);
std::string toString(TicketCategory category);
std::string toString(Severity severity);
std::string toString(TicketStatus status);


//Абстрактный базовый класс участника системы
class User {
public:
    User(const std::string& id, const std::string& name);
    virtual ~User() = default;

    const std::string& getId() const { return id_; }
    const std::string& getName() const { return name_; }

    // Виртуальный метод, у каждого наследника своя роль
    virtual UserRole getRole() const = 0;

    // Виртуальные проверки прав на действия с тикетами
    virtual bool canAssignTickets() const { return false; }
    virtual bool canResolveTickets() const { return false; }
    virtual bool canCloseTickets() const { return false; }
    virtual bool canEscalateTickets() const { return false; }
    virtual std::string describe() const;

private:
    std::string id_;
    std::string name_;
};


// Клиент, может создавать заявки и закрывать решённые обращения
class Client : public User {
public:
    Client(const std::string& id, const std::string& name, ClientTier tier);

    UserRole getRole() const override { return UserRole::Client; }
    ClientTier getTier() const { return tier_; }
    bool canCloseTickets() const override { return true; }
    std::string describe() const override;

private:
    ClientTier tier_;
};


// Оператор поддержки
class SupportAgent : public User {
public:
    SupportAgent(const std::string& id,
    const std::string& name,
    const std::vector<TicketCategory>& skills,
    int maxActiveTickets = 5);

    UserRole getRole() const override { return UserRole::Agent; }
    const std::vector<TicketCategory>& getSkills() const { return skills_; }
    int getMaxActiveTickets() const { return maxActiveTickets_; }

    // Умеет ли оператор работать с указанной категорией
    bool hasSkill(TicketCategory category) const;

    bool canResolveTickets() const override { return true; }
    bool canEscalateTickets() const override { return true; }
    std::string describe() const override;

private:
    std::vector<TicketCategory> skills_; // Скиллы оператора
    int maxActiveTickets_; // Максимальное число одновременно открытых заявок
};


// Руководитель, может назначать и эскалировать заявки
class Supervisor : public User {
public:
    Supervisor(const std::string& id, const std::string& name);

    UserRole getRole() const override { return UserRole::Supervisor; }
    bool canAssignTickets() const override { return true; }
    bool canResolveTickets() const override { return true; }
    bool canCloseTickets() const override { return true; }
    bool canEscalateTickets() const override { return true; }
};

// Заявка (тикет) в службу поддержки
class Ticket {
public:
    Ticket() = default;
    Ticket(int id,
           const std::string& title,
           const std::string& description,
           TicketCategory category,
           Severity severity,
           const std::string& clientId,
           ClientTier clientTier,
           int createdHour,
           int slaDeadlineHour,
           double initialPriority);

    // Геттеры
    int getId() const { return id_; }
    const std::string& getTitle() const { return title_; }
    const std::string& getDescription() const { return description_; }
    TicketCategory getCategory() const { return category_; }
    Severity getSeverity() const { return severity_; }
    const std::string& getClientId() const { return clientId_; }
    ClientTier getClientTier() const { return clientTier_; }
    const std::string& getAgentId() const { return agentId_; }
    TicketStatus getStatus() const { return status_; }
    int getCreatedHour() const { return createdHour_; }
    int getSlaDeadlineHour() const { return slaDeadlineHour_; }
    int getResolvedHour() const { return resolvedHour_; }
    double getPriority() const { return priority_; }
    const std::vector<std::string>& getComments() const { return comments_; }
    const std::vector<std::string>& getHistory() const { return history_; }

    // Активен ли тикет (не решён и не закрыт)
    bool isActive() const;
    // Нарушен ли срок SLA на момент времени currentHour
    bool isSlaBreached(int currentHour) const;

    // Таблица переходов конечного автомата статусов
    static bool canTransition(TicketStatus from, TicketStatus to);

    // Операции над тикетом (проверяют права actor и пишут в history_)
    void assignTo(const std::string& agentId, const User& actor, int currentHour);
    void changeStatus(TicketStatus nextStatus, const User& actor, int currentHour, const std::string& note = "");
    void escalate(const User& actor, int currentHour, const std::string& reason);
    void addComment(const User& author, const std::string& text, int currentHour);
    void updatePriority(double newPriority);

    // Служебный метод для восстановления сохранённого состояния при чтении из файла
    void restoreState(TicketStatus status,
                      const std::string& agentId,
                      int resolvedHour,
                      double priority,
                      const std::vector<std::string>& comments,
                      const std::vector<std::string>& history);

private:
    // Выравнивание полей при создании тикета
    void normalize();

    int id_ = 0;
    std::string title_;
    std::string description_;
    TicketCategory category_ = TicketCategory::Technical;
    Severity severity_ = Severity::Low;
    std::string clientId_;
    ClientTier clientTier_ = ClientTier::Standard;
    std::string agentId_; // Пустая строка, если оператор ещё не назначен
    TicketStatus status_ = TicketStatus::New;
    int createdHour_ = 0;
    int slaDeadlineHour_ = 24;
    int resolvedHour_ = -1; // -1 означает, что заявка ещё не была решена
    double priority_ = 0.0;
    std::vector<std::string> comments_;
    std::vector<std::string> history_;
};

} // namespace support
