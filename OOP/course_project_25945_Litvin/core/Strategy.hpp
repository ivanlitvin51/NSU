#pragma once

#include "Models.hpp"

#include <string>
#include <vector>

namespace support {

// Интерфейс стратегии назначения оператора
class AssignmentStrategy {
public:
    virtual ~AssignmentStrategy() = default;
    virtual std::string name() const = 0;

    // Возвращает id выбранного оператора или пустую строку, если подходящего нет
    virtual std::string selectAgent(const Ticket& ticket,
                                    const std::vector<SupportAgent>& agents,
                                    const std::vector<Ticket>& allTickets) const = 0;
};

// Подбор оператора по навыку и минимальной загрузке
class SkillAndLoadStrategy : public AssignmentStrategy {
public:
    std::string name() const override { return "SkillAndLoad"; }
    std::string selectAgent(const Ticket& ticket,
                            const std::vector<SupportAgent>& agents,
                            const std::vector<Ticket>& allTickets) const override;
};

// Подбор любого свободного оператора с минимальной загрузкой
class LeastLoadStrategy : public AssignmentStrategy {
public:
    std::string name() const override { return "LeastLoad"; }
    std::string selectAgent(const Ticket& ticket,
                            const std::vector<SupportAgent>& agents,
                            const std::vector<Ticket>& allTickets) const override;
};

} // namespace support
