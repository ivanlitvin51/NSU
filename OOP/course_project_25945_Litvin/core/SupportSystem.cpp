#include "SupportSystem.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <stdexcept>

namespace support {
namespace {

// Приводит строку к нижнему регистру для регистронезависимого поиска
std::string toLower(const std::string& s) {
    std::string out = s;
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

// Заменяет переносы строк на пробелы, чтобы при построчном сохранении в файл не ломался формат
std::string sanitizeLine(const std::string& s) {
    std::string out = s;
    for (char& ch : out) {
        if (ch == '\n' || ch == '\r') {
            ch = ' ';
        }
    }
    return out;
}

} // namespace

// По умолчанию активна стратегия подбора по навыкам и минимальной загрузке
SupportSystem::SupportSystem() : strategy_(&skillStrategy_) {}

void SupportSystem::addClient(const Client& client) {
    clients_.push_back(client);
}

void SupportSystem::addAgent(const SupportAgent& agent) {
    agents_.push_back(agent);
}

void SupportSystem::addSupervisor(const Supervisor& supervisor) {
    supervisors_.push_back(supervisor);
}

const User* SupportSystem::findUser(const std::string& userId) const {
    for (const Client& c : clients_) {
        if (c.getId() == userId) return &c;
    }
    for (const SupportAgent& a : agents_) {
        if (a.getId() == userId) return &a;
    }
    for (const Supervisor& s : supervisors_) {
        if (s.getId() == userId) return &s;
    }
    return nullptr;
}

double SupportSystem::calculatePriority(Severity severity, ClientTier tier, TicketStatus status, int waitHours) {
    // Чем дольше ждёт тикет, тем выше его приоритет
    double score = 3.0 * static_cast<int>(severity) + 1.5 * static_cast<int>(tier) + 0.25 * (waitHours > 0 ? waitHours : 0);
    if (status == TicketStatus::Escalated) {
        score += 3.0;
    }
    return score;
}

int SupportSystem::calculateSlaHours(Severity severity, ClientTier tier) {
    int baseHours = 24;
    switch (severity) {
        case Severity::Critical: baseHours = 2; break;
        case Severity::High:     baseHours = 6; break;
        case Severity::Medium:   baseHours = 12; break;
        case Severity::Low:      baseHours = 24; break;
    }

    // Более высокий тариф сокращает допустимое время реакции
    double factor = 1.0;
    if (tier == ClientTier::Business) factor = 0.75;
    else if (tier == ClientTier::Enterprise) factor = 0.5;

    int result = static_cast<int>(baseHours * factor);
    return result < 1 ? 1 : result;
}

int SupportSystem::createTicket(const std::string& clientId,
const std::string& title,
const std::string& description,
TicketCategory category,
Severity severity) {
    const Client* client = nullptr;
    for (const Client& c : clients_) {
        if (c.getId() == clientId) {
            client = &c;
            break;
        }
    }
    if (client == nullptr) {
        throw std::runtime_error("Client not found: " + clientId);
    }
    int deadline = currentHour_ + calculateSlaHours(severity, client->getTier());
    double priority = calculatePriority(severity, client->getTier(), TicketStatus::New, 0);
    int id = nextTicketId_++;
    tickets_.push_back(Ticket(id, title, description, category, severity,
                            client->getId(), client->getTier(),
                            currentHour_, deadline, priority));
    return id;
}

void SupportSystem::assignTicket(int ticketId, const std::string& agentId, const std::string& actorId) {
    const User& actor = requireUser(actorId);
    const User* target = findUser(agentId);
    if (target == nullptr || target->getRole() != UserRole::Agent) {
        throw std::runtime_error("Agent not found: " + agentId);
    }
    Ticket& ticket = requireTicket(ticketId);
    ticket.assignTo(agentId, actor, currentHour_);
}

bool SupportSystem::autoAssignTicket(int ticketId, const std::string& actorId) {
    const User& actor = requireUser(actorId);
    Ticket& ticket = requireTicket(ticketId);

    // Выбираем оператора через текущую стратегию
    std::string chosenAgent = strategy_->selectAgent(ticket, agents_, tickets_);
    if (chosenAgent.empty()) {
        return false;
    }
    ticket.assignTo(chosenAgent, actor, currentHour_);
    return true;
}

void SupportSystem::changeStatus(int ticketId,
TicketStatus nextStatus,
const std::string& actorId,
const std::string& note) {
    const User& actor = requireUser(actorId);
    Ticket& ticket = requireTicket(ticketId);
    ticket.changeStatus(nextStatus, actor, currentHour_, note);
}

void SupportSystem::addComment(int ticketId, const std::string& authorId, const std::string& text) {
    const User& author = requireUser(authorId);
    Ticket& ticket = requireTicket(ticketId);
    ticket.addComment(author, text, currentHour_);
}

void SupportSystem::advanceTime(int hours) {
    if (hours <= 0) return;
    currentHour_ += hours;

    // Обновляем приоритеты всех активных тикетов в очереди
    for (Ticket& t : tickets_) {
        if (t.isActive()) {
            int waitHours = currentHour_ - t.getCreatedHour();
            t.updatePriority(calculatePriority(
                t.getSeverity(), t.getClientTier(), t.getStatus(), waitHours));
        }
    }
}

std::vector<int> SupportSystem::checkSlaAndEscalate(const std::string& supervisorId) {
    const User& sup = requireUser(supervisorId);
    std::vector<int> escalatedIds;

    // Эскалируем все тикеты, которые нарушили SLA и ещё не эскалированы
    for (Ticket& t : tickets_) {
        if (t.isActive() && t.getStatus() != TicketStatus::Escalated &&
            t.isSlaBreached(currentHour_)) {
            t.escalate(sup, currentHour_, "SLA deadline exceeded");
            int waitHours = currentHour_ - t.getCreatedHour();
            t.updatePriority(calculatePriority(
                t.getSeverity(), t.getClientTier(), t.getStatus(), waitHours));
            escalatedIds.push_back(t.getId());
        }
    }
    return escalatedIds;
}

const Ticket* SupportSystem::findTicket(int ticketId) const {
    for (const Ticket& t : tickets_) {
        if (t.getId() == ticketId) {
            return &t;
        }
    }
    return nullptr;
}

// Приоритет тикета определяется по формуле приоритет > дедлайн SLA < ID
std::vector<Ticket> SupportSystem::getPrioritizedQueue() const {
    std::vector<Ticket> queue;
    for (const Ticket& t : tickets_) {
        if (t.isActive()) {
            queue.push_back(t);
        }
    }

    std::sort(queue.begin(), queue.end(), [](const Ticket& a, const Ticket& b) {
        if (a.getPriority() != b.getPriority()) {
            return a.getPriority() > b.getPriority();
        }
        if (a.getSlaDeadlineHour() != b.getSlaDeadlineHour()) {
            return a.getSlaDeadlineHour() < b.getSlaDeadlineHour();
        }
        return a.getId() < b.getId();
    });
    return queue;
}

// Поиск тикетов по тексту в заголовке или описании
std::vector<Ticket> SupportSystem::searchByText(const std::string& query) const {
    std::vector<Ticket> result;
    std::string needle = toLower(query);
    for (const Ticket& t : tickets_) {
        if (toLower(t.getTitle()).find(needle) != std::string::npos ||
            toLower(t.getDescription()).find(needle) != std::string::npos) {
            result.push_back(t);
        }
    }
    return result;
}

// Подсчёт активных тикетов у конкретного агента
int SupportSystem::countAgentActiveTickets(const std::string& agentId) const {
    int count = 0;
    for (const Ticket& t : tickets_) {
        if (t.isActive() && t.getAgentId() == agentId) {
            ++count;
        }
    }
    return count;
}

// Сбор общей статистики по системе
SystemMetrics SupportSystem::computeMetrics() const {
    SystemMetrics m;
    m.totalTickets = static_cast<int>(tickets_.size());
    int totalResHours = 0;
    int resCount = 0;

    for (const Ticket& t : tickets_) {
        if (t.isActive()) ++m.openTickets;
        if (t.getStatus() == TicketStatus::Resolved) ++m.resolvedTickets;
        if (t.getStatus() == TicketStatus::Closed) ++m.closedTickets;
        if (t.getStatus() == TicketStatus::Escalated) ++m.escalatedTickets;
        if (t.isSlaBreached(currentHour_)) ++m.slaBreachedTickets;
        if (t.getResolvedHour() >= 0) {
            totalResHours += (t.getResolvedHour() - t.getCreatedHour());
            ++resCount;
        }
    }
    if (m.totalTickets > 0) {
        int ok = m.totalTickets - m.slaBreachedTickets;
        m.slaCompliancePercent = 100.0 * ok / m.totalTickets;
    }
    if (resCount > 0) {
        m.averageResolutionHours = static_cast<double>(totalResHours) / resCount;
    }
    return m;
}

void SupportSystem::saveToFile(const std::string& filePath) const {
    std::ofstream out(filePath);
    if (!out) {
        throw std::runtime_error("Cannot open file for writing: " + filePath);
    }

    // Сохраняем текущее состояние системы в файл
    out << currentHour_ << '\n';
    out << nextTicketId_ << '\n';
    out << tickets_.size() << '\n';

    for (const Ticket& t : tickets_) {
        out << t.getId() << '\n'
            << sanitizeLine(t.getTitle()) << '\n'
            << sanitizeLine(t.getDescription()) << '\n'
            << static_cast<int>(t.getCategory()) << '\n'
            << static_cast<int>(t.getSeverity()) << '\n'
            << t.getClientId() << '\n'
            << static_cast<int>(t.getClientTier()) << '\n'
            << t.getAgentId() << '\n'
            << static_cast<int>(t.getStatus()) << '\n'
            << t.getCreatedHour() << '\n'
            << t.getSlaDeadlineHour() << '\n'
            << t.getResolvedHour() << '\n'
            << t.getPriority() << '\n';

        out << t.getComments().size() << '\n';
        for (const std::string& c : t.getComments()) {
            out << sanitizeLine(c) << '\n';
        }
        out << t.getHistory().size() << '\n';
        for (const std::string& h : t.getHistory()) {
            out << sanitizeLine(h) << '\n';
        }
    }
}

void SupportSystem::loadFromFile(const std::string& filePath) {
    std::ifstream in(filePath);
    if (!in) {
        return;
    }

    int loadedHour = 0;
    int loadedNextId = 1;
    std::size_t count = 0;
    if (!(in >> loadedHour >> loadedNextId >> count)) {
        return;
    }
    in.ignore(1024, '\n');

    std::vector<Ticket> loadedTickets;
    for (std::size_t i = 0; i < count; ++i) {
        int id = 0, cat = 0, sev = 0, tier = 1, st = 0;
        int created = 0, deadline = 0, resolved = -1;
        double priority = 0.0;
        std::string title, desc, clientId, agentId;

        in >> id; in.ignore(1024, '\n');
        std::getline(in, title);
        std::getline(in, desc);
        in >> cat >> sev; in.ignore(1024, '\n');
        std::getline(in, clientId);
        in >> tier; in.ignore(1024, '\n');
        std::getline(in, agentId);
        in >> st >> created >> deadline >> resolved >> priority;
        in.ignore(1024, '\n');

        std::size_t commentCount = 0;
        in >> commentCount; in.ignore(1024, '\n');
        std::vector<std::string> comments(commentCount);
        for (std::size_t j = 0; j < commentCount; ++j) {
            std::getline(in, comments[j]);
        }

        std::size_t historyCount = 0;
        in >> historyCount; in.ignore(1024, '\n');
        std::vector<std::string> history(historyCount);
        for (std::size_t j = 0; j < historyCount; ++j) {
            std::getline(in, history[j]);
        }

        Ticket t(id, title, desc,
                 static_cast<TicketCategory>(cat),
                 static_cast<Severity>(sev),
                 clientId,
                 static_cast<ClientTier>(tier),
                 created, deadline, priority);
        t.restoreState(static_cast<TicketStatus>(st), agentId, resolved, priority, comments, history);
        loadedTickets.push_back(t);
    }

    currentHour_ = loadedHour;
    nextTicketId_ = loadedNextId;
    tickets_ = loadedTickets;
}

Ticket& SupportSystem::requireTicket(int ticketId) {
    for (Ticket& t : tickets_) {
        if (t.getId() == ticketId) {
            return t;
        }
    }
    throw std::runtime_error("Ticket not found: #" + std::to_string(ticketId));
}

const User& SupportSystem::requireUser(const std::string& userId) const {
    const User* user = findUser(userId);
    if (user == nullptr) {
        throw std::runtime_error("User not found: " + userId);
    }
    return *user;
}

} // namespace support
