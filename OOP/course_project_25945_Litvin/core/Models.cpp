#include "Models.hpp"

#include <stdexcept>

namespace support {

std::string toString(UserRole role) {
    switch (role) {
        case UserRole::Client:     return "Client";
        case UserRole::Agent:      return "Agent";
        case UserRole::Supervisor: return "Supervisor";
    }
    return "Unknown";
}

std::string toString(ClientTier tier) {
    switch (tier) {
        case ClientTier::Standard:   return "Standard";
        case ClientTier::Business:   return "Business";
        case ClientTier::Enterprise: return "Enterprise";
    }
    return "Unknown";
}

std::string toString(TicketCategory category) {
    switch (category) {
        case TicketCategory::Technical: return "Technical";
        case TicketCategory::Access:    return "Access";
        case TicketCategory::Billing:   return "Billing";
        case TicketCategory::Bug:       return "Bug";
    }
    return "Unknown";
}

std::string toString(Severity severity) {
    switch (severity) {
        case Severity::Low:      return "Low";
        case Severity::Medium:   return "Medium";
        case Severity::High:     return "High";
        case Severity::Critical: return "Critical";
    }
    return "Unknown";
}

std::string toString(TicketStatus status) {
    switch (status) {
        case TicketStatus::New:        return "New";
        case TicketStatus::Assigned:   return "Assigned";
        case TicketStatus::InProgress: return "InProgress";
        case TicketStatus::Resolved:   return "Resolved";
        case TicketStatus::Closed:     return "Closed";
        case TicketStatus::Escalated:  return "Escalated";
    }
    return "Unknown";
}

// Реализация иерархии пользователей

User::User(const std::string& id, const std::string& name)
    : id_(id), name_(name) {
    if (id_.empty() || name_.empty()) {
        throw std::invalid_argument("User id and name must not be empty");
    }
}

std::string User::describe() const {
    return "[" + toString(getRole()) + "] " + name_ + " (" + id_ + ")";
}

Client::Client(const std::string& id, const std::string& name, ClientTier tier)
    : User(id, name), tier_(tier) {}

std::string Client::describe() const {
    return User::describe() + " | Tier: " + toString(tier_);
}

SupportAgent::SupportAgent(const std::string& id,
    const std::string& name,
    const std::vector<TicketCategory>& skills,
    int maxActiveTickets)
    : User(id, name), skills_(skills), maxActiveTickets_(maxActiveTickets) {
    // Гарантируем, что оператор может вести хотя бы 1 заявку
    if (maxActiveTickets_ < 1) {
        maxActiveTickets_ = 1;
    }
}

bool SupportAgent::hasSkill(TicketCategory category) const {
    for (TicketCategory s : skills_) {
        if (s == category) {
            return true;
        }
    }
    return false;
}

std::string SupportAgent::describe() const {
    std::string result = User::describe() + " | Max: " + std::to_string(maxActiveTickets_) + " | Skills: ";
    for (std::size_t i = 0; i < skills_.size(); ++i) {
        if (i > 0) result += ", ";
        result += toString(skills_[i]);
    }
    return result;
}

Supervisor::Supervisor(const std::string& id, const std::string& name)
    : User(id, name) {}

// Реализация класса Ticket

Ticket::Ticket(int id,
    const std::string& title,
    const std::string& description,
    TicketCategory category,
    Severity severity,
    const std::string& clientId,
    ClientTier clientTier,
    int createdHour,
    int slaDeadlineHour,
    double initialPriority)
        : id_(id),
        title_(title),
        description_(description),
        category_(category),
        severity_(severity),
        clientId_(clientId),
        clientTier_(clientTier),
        status_(TicketStatus::New),
        createdHour_(createdHour),
        slaDeadlineHour_(slaDeadlineHour),
        resolvedHour_(-1),
        priority_(initialPriority) {
    normalize();
    history_.push_back("[h=" + std::to_string(createdHour_) + "] Created by " + clientId_);
}

void Ticket::normalize() {
    if (id_ <= 0) {
        throw std::invalid_argument("Ticket id must be positive");
    }
    if (title_.empty()) {
        title_ = "Untitled ticket";
    }
    if (createdHour_ < 0) {
        createdHour_ = 0;
    }
    if (slaDeadlineHour_ <= createdHour_) {
        slaDeadlineHour_ = createdHour_ + 1;
    }
    if (priority_ < 0.0) {
        priority_ = 0.0;
    }
}

bool Ticket::isActive() const {
    return status_ != TicketStatus::Resolved && status_ != TicketStatus::Closed;
}

bool Ticket::isSlaBreached(int currentHour) const {
    // Для уже решённых/закрытых заявок сравниваем фактический час решения с дедлайном
    if (status_ == TicketStatus::Resolved || status_ == TicketStatus::Closed) {
        return resolvedHour_ > slaDeadlineHour_;
    }
    // Для открытых заявок сравниваем текущее время с дедлайном
    return currentHour > slaDeadlineHour_;
}

bool Ticket::canTransition(TicketStatus from, TicketStatus to) {
    // Конечный автомат допустимых переходов между статусами
    switch (from) {
        case TicketStatus::New:
            return to == TicketStatus::Assigned || to == TicketStatus::Escalated || to == TicketStatus::Closed;
        case TicketStatus::Assigned:
            return to == TicketStatus::InProgress || to == TicketStatus::Escalated || to == TicketStatus::Closed;
        case TicketStatus::InProgress:
            return to == TicketStatus::Resolved || to == TicketStatus::Escalated;
        case TicketStatus::Escalated:
            return to == TicketStatus::Assigned || to == TicketStatus::InProgress || to == TicketStatus::Resolved;
        case TicketStatus::Resolved:
            return to == TicketStatus::Closed || to == TicketStatus::InProgress;
        case TicketStatus::Closed:
            return false;
    }
    return false;
}

void Ticket::assignTo(const std::string& agentId, const User& actor, int currentHour) {
    if (!actor.canAssignTickets()) {
        throw std::runtime_error("User cannot assign tickets");
    }
    if (!isActive()) {
        throw std::logic_error("Cannot assign resolved or closed ticket");
    }
    agentId_ = agentId;
    if (status_ == TicketStatus::New || status_ == TicketStatus::Escalated) {
        status_ = TicketStatus::Assigned;
    }
    history_.push_back("[h=" + std::to_string(currentHour) + "] Assigned to " + agentId +
                       " by " + actor.getId());
}

void Ticket::changeStatus(TicketStatus nextStatus,
                          const User& actor,
                          int currentHour,
                          const std::string& note) {
    // Проверка допустимости перехода статуса
    if (!canTransition(status_, nextStatus)) {
        throw std::logic_error("Invalid transition: " + toString(status_) +
                               " -> " + toString(nextStatus));
    }
    // Взять в работу можно только назначенный тикет
    if (nextStatus == TicketStatus::InProgress && agentId_.empty()) {
        throw std::logic_error("Ticket must be assigned before InProgress");
    }
    // Проверка прав пользователя
    if ((nextStatus == TicketStatus::InProgress || nextStatus == TicketStatus::Resolved) &&
        !actor.canResolveTickets()) {
        throw std::runtime_error("User lacks permission to resolve/work on ticket");
    }
    if (nextStatus == TicketStatus::Closed && !actor.canCloseTickets()) {
        throw std::runtime_error("User lacks permission to close ticket");
    }
    if (nextStatus == TicketStatus::Escalated && !actor.canEscalateTickets()) {
        throw std::runtime_error("User lacks permission to escalate ticket");
    }

    TicketStatus prev = status_;
    status_ = nextStatus;
    if (nextStatus == TicketStatus::Resolved) {
        resolvedHour_ = currentHour;
    }

    std::string record = "[h=" + std::to_string(currentHour) + "] " +
                         toString(prev) + " -> " + toString(nextStatus) +
                         " by " + actor.getId();
    if (!note.empty()) {
        record += " (" + note + ")";
    }
    history_.push_back(record);
}

void Ticket::escalate(const User& actor, int currentHour, const std::string& reason) {
    if (!actor.canEscalateTickets()) {
        throw std::runtime_error("User cannot escalate tickets");
    }
    if (!isActive() || status_ == TicketStatus::Escalated) {
        return;
    }
    TicketStatus prev = status_;
    status_ = TicketStatus::Escalated;
    history_.push_back("[h=" + std::to_string(currentHour) + "] Escalated from " +
                       toString(prev) + " (" + reason + ")");
}

void Ticket::addComment(const User& author, const std::string& text, int currentHour) {
    if (text.empty()) {
        throw std::invalid_argument("Comment cannot be empty");
    }
    comments_.push_back("[h=" + std::to_string(currentHour) + "] " +
                        author.getName() + ": " + text);
    history_.push_back("[h=" + std::to_string(currentHour) + "] Comment by " + author.getId());
}

void Ticket::updatePriority(double newPriority) {
    priority_ = (newPriority < 0.0) ? 0.0 : newPriority;
}

void Ticket::restoreState(TicketStatus status,
                          const std::string& agentId,
                          int resolvedHour,
                          double priority,
                          const std::vector<std::string>& comments,
                          const std::vector<std::string>& history) {
    status_ = status;
    agentId_ = agentId;
    resolvedHour_ = resolvedHour;
    priority_ = priority;
    comments_ = comments;
    history_ = history;
}

} // namespace support
