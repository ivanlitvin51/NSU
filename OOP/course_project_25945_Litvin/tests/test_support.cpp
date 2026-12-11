#include "Models.hpp"
#include "SupportSystem.hpp"

#include <gtest/gtest.h>
#include <cstdio>
#include <stdexcept>
#include <string>

using namespace support;

namespace {

// Стандартный набор пользователей для тестов
SupportSystem makeSampleSystem() {
    SupportSystem sys;
    sys.addClient(Client("c1", "Alice", ClientTier::Standard));
    sys.addClient(Client("c2", "VIP", ClientTier::Enterprise));
    sys.addAgent(SupportAgent("a1", "Bob", {TicketCategory::Technical}, 2));
    sys.addAgent(SupportAgent("a2", "Carol",
                              {TicketCategory::Technical, TicketCategory::Billing}, 2));
    sys.addSupervisor(Supervisor("s1", "Lead"));
    return sys;
}

} // namespace

// Конечный автомат статусов и права ролей
TEST(SupportSystemTest, LifecycleAndPermissions) {
    SupportSystem sys = makeSampleSystem();
    int id = sys.createTicket("c1", "Login bug", "Token fails",
                              TicketCategory::Technical, Severity::High);

    const Ticket* t = sys.findTicket(id);
    ASSERT_NE(t, nullptr);
    EXPECT_EQ(t->getStatus(), TicketStatus::New);

    // Нельзя перепрыгнуть из New сразу в Resolved
    EXPECT_THROW(sys.changeStatus(id, TicketStatus::Resolved, "a1"), std::logic_error);

    // Клиент не имеет права назначать операторов
    EXPECT_THROW(sys.assignTicket(id, "a1", "c1"), std::runtime_error);

    // Руководитель назначает оператора, далее тикет проходит весь цикл до закрытия
    sys.assignTicket(id, "a1", "s1");
    EXPECT_EQ(sys.findTicket(id)->getStatus(), TicketStatus::Assigned);

    sys.changeStatus(id, TicketStatus::InProgress, "a1");
    sys.changeStatus(id, TicketStatus::Resolved, "a1");
    sys.changeStatus(id, TicketStatus::Closed, "c1");
    EXPECT_EQ(sys.findTicket(id)->getStatus(), TicketStatus::Closed);
}

    // Рост приоритета при ожидании
TEST(SupportSystemTest, PriorityAgingPreventsStarvation) {
    SupportSystem sys = makeSampleSystem();
    int lowId = sys.createTicket("c1", "Minor typo", "Text",
                                 TicketCategory::Technical, Severity::Low);
    double initialPriority = sys.findTicket(lowId)->getPriority();

    // Через 60 часов ожидания старый тикет поднимается в приоритете
    sys.advanceTime(60);
    EXPECT_GT(sys.findTicket(lowId)->getPriority(), initialPriority);

    // Новый критический тикет (wait=0) уже оказывается ниже застоявшегося тикета
    int highId = sys.createTicket("c2", "Outage", "Auth down",
                                  TicketCategory::Technical, Severity::Critical);

    auto queue = sys.getPrioritizedQueue();
    ASSERT_EQ(queue.size(), 2u);
    EXPECT_EQ(queue[0].getId(), lowId);
    EXPECT_EQ(queue[1].getId(), highId);
}

// Стратегии назначения и лимит агента
TEST(SupportSystemTest, AssignmentStrategiesAndCapacity) {
    SupportSystem sys = makeSampleSystem();
    int t1 = sys.createTicket("c1", "Tech 1", "D1", TicketCategory::Technical, Severity::Medium);
    int t2 = sys.createTicket("c1", "Tech 2", "D2", TicketCategory::Technical, Severity::Medium);
    int t3 = sys.createTicket("c1", "Bill 1", "D3", TicketCategory::Billing, Severity::Medium);
    int t4 = sys.createTicket("c1", "Bill 2", "D4", TicketCategory::Billing, Severity::Low);

    EXPECT_TRUE(sys.autoAssignTicket(t1, "s1"));
    EXPECT_TRUE(sys.autoAssignTicket(t2, "s1"));
    EXPECT_TRUE(sys.autoAssignTicket(t3, "s1"));

    EXPECT_EQ(sys.findTicket(t1)->getAgentId(), "a1");
    EXPECT_EQ(sys.findTicket(t2)->getAgentId(), "a2");
    EXPECT_EQ(sys.findTicket(t3)->getAgentId(), "a2");

    // У a2 уже 2 тикета (лимит=2), поэтому для Billing больше нет агентов по навыку
    EXPECT_FALSE(sys.autoAssignTicket(t4, "s1"));

    // Переключаем стратегию на LeastLoad — теперь назначится на свободного a1
    sys.useLeastLoadStrategy();
    EXPECT_TRUE(sys.autoAssignTicket(t4, "s1"));
    EXPECT_EQ(sys.findTicket(t4)->getAgentId(), "a1");
}

// Расчёт SLA, эскалация и метрики
TEST(SupportSystemTest, SlaBreachEscalationAndMetrics) {
    SupportSystem sys = makeSampleSystem();
    int stdCrit = sys.createTicket("c1", "Std", "D", TicketCategory::Technical, Severity::Critical);
    int entCrit = sys.createTicket("c2", "Ent", "D", TicketCategory::Technical, Severity::Critical);

    // Базовый SLA для Critical = 2ч; для Standard -> 2ч, для Enterprise (x0.5) -> 1ч
    EXPECT_EQ(sys.findTicket(stdCrit)->getSlaDeadlineHour(), 2);
    EXPECT_EQ(sys.findTicket(entCrit)->getSlaDeadlineHour(), 1);

    sys.advanceTime(2); // currentHour = 2 -> заявка Enterprise уже просрочена (2 > 1)
    auto escalated = sys.checkSlaAndEscalate("s1");
    ASSERT_EQ(escalated.size(), 1u);
    EXPECT_EQ(escalated[0], entCrit);
    EXPECT_EQ(sys.findTicket(entCrit)->getStatus(), TicketStatus::Escalated);

    SystemMetrics m = sys.computeMetrics();
    EXPECT_EQ(m.totalTickets, 2);
    EXPECT_EQ(m.escalatedTickets, 1);
    EXPECT_EQ(m.slaBreachedTickets, 1);
}

// Сохранение и загрузка заявок из файла
TEST(SupportSystemTest, SaveAndLoadPreservesTickets) {
    const std::string path = "test_simple_db.txt";
    std::remove(path.c_str());

    {
        SupportSystem sys = makeSampleSystem();
        int id = sys.createTicket("c1", "Printer offline", "Floor 3",
                                  TicketCategory::Technical, Severity::Medium);
        sys.assignTicket(id, "a1", "s1");
        sys.addComment(id, "c1", "Please check today");
        sys.saveToFile(path);
    }

    SupportSystem reloaded = makeSampleSystem();
    reloaded.loadFromFile(path);
    const Ticket* loaded = reloaded.findTicket(1);
    ASSERT_NE(loaded, nullptr);
    EXPECT_EQ(loaded->getTitle(), "Printer offline");
    EXPECT_EQ(loaded->getStatus(), TicketStatus::Assigned);
    EXPECT_EQ(loaded->getAgentId(), "a1");
    ASSERT_EQ(loaded->getComments().size(), 1u);

    std::remove(path.c_str());
}
