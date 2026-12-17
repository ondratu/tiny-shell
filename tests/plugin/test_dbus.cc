#include "host_fixture.h"

#include <cmath>
#include <memory>

#include "fake_bus.h"
#include "private_bus.h"

#ifdef TINY_HAVE_LUA

// `tiny.dbus` of the plugins, on buses without a daemon: what a plugin sends,
// what it gets back, and what ends with it.

namespace {

using tiny::dbus::Bus;
using tiny::dbus::BusType;
using tiny::dbus::Message;
using tiny::dbus::Value;

//! A function of the plugin that shows a value as a text, the keys sorted
const char* const show =
        "local function show(v)\n"
        "  if type(v) ~= 'table' then\n"
        "    if type(v) == 'string' then return \"'\" .. v .. \"'\" end\n"
        "    return tostring(v)\n"
        "  end\n"
        "  local keys = {}\n"
        "  for k in pairs(v) do keys[#keys + 1] = k end\n"
        "  table.sort(keys, function(a, b) return tostring(a) < tostring(b) "
        "end)\n"
        "  local out = {}\n"
        "  for _, k in ipairs(keys) do\n"
        "    out[#out + 1] = tostring(k) .. '=' .. show(v[k])\n"
        "  end\n"
        "  return '{' .. table.concat(out, ',') .. '}'\n"
        "end\n";

class DbusPluginTest : public HostTest {
  protected:
    DbusPluginTest()
    {
        services.connect_bus =
                [this](BusType type,
                       std::string& error) -> std::unique_ptr<Bus> {
            ++connects;
            if (refuse) {
                error = "no bus here";
                return nullptr;
            }
            if (type == BusType::System) {
                return system.connect(loop.timers);
            }
            return (connects_to_session++ == 0 ? session : session_again)
                    .connect(loop.timers);
        };
    }

    void start(const std::string& lua)
    {
        tree.add("d", show + lua);
        host = std::make_unique<PluginHost>(services);
        host->apply(tree.find(), config);
    }

    void pump()
    {
        session.pump();
        session_again.pump();
        system.pump();
    }

    //! Run the loop and the buses until the log has the text
    bool wait(const std::string& text)
    {
        return loop.run_until(
                [&] {
                    pump();
                    return logged(text);
                },
                2s);
    }

    //! Run the loop and the buses for a moment
    void settle()
    {
        loop.run_until(
                [&] {
                    pump();
                    return false;
                },
                100ms);
    }

    FakeDaemon session;
    FakeDaemon session_again;
    FakeDaemon system;
    int connects = 0;
    int connects_to_session = 0;
    bool refuse = false;
    std::unique_ptr<PluginHost> host; //!< first to go: it uses the buses
};

TEST_F(DbusPluginTest, a_computer_without_a_bus_gives_nil_and_the_reason)
{
    refuse = true;
    start("local bus, err = tiny.dbus.system()\n"
          "tiny.log('bus=' .. tostring(bus), 'err=' .. tostring(err))\n");
    EXPECT_TRUE(logged("bus=nil err=no bus here"));
}

TEST_F(DbusPluginTest, nothing_connects_until_a_plugin_asks)
{
    start("tiny.log('hello')\n");
    EXPECT_EQ(connects, 0);
}

TEST_F(DbusPluginTest, a_call_gets_the_values_of_the_reply_later)
{
    session.answer("Get",
                   {Value::string("text"), Value::int32(-5),
                    Value::uint64(5000000000), Value::boolean(true),
                    Value::real(1.5), Value::strings({"a", "b"}),
                    Value::dictionary({{"k", Value::int32(1)}}),
                    Value::bytes("ab"), Value::variant(Value::string("in"))});
    start("local bus = tiny.dbus.session()\n"
          "bus:call({dest = 'a.b', path = '/a', interface = 'a.b', member = "
          "'Get'}, function(r)\n"
          "  tiny.log('ok=' .. tostring(r.ok), show(r.values))\n"
          "end)\n"
          "tiny.log('after the call')\n");
    EXPECT_TRUE(logged("after the call"));
    EXPECT_FALSE(logged("ok="));
    ASSERT_TRUE(wait("ok=true"));
    EXPECT_TRUE(logged("{1='text',2=-5,3=5000000000,4=true,5=1.5,"
                       "6={1='a',2='b'},7={k=1},8='ab',9='in'}"));
}

TEST_F(DbusPluginTest, a_number_above_the_range_of_lua_is_a_float)
{
    session.answer("Big", {Value::uint64(UINT64_MAX), Value::int64(INT64_MIN)});
    start("tiny.dbus.session():call({dest = 'a.b', path = '/a', interface = "
          "'a.b', member = 'Big'}, function(r)\n"
          "  tiny.log(math.type(r.values[1]), math.type(r.values[2]))\n"
          "end)\n");
    ASSERT_TRUE(wait("float integer"));
}

TEST_F(DbusPluginTest, a_dictionary_keeps_its_keys_and_drops_those_of_no_use)
{
    session.answer(
            "Dict",
            {Value::array("{us}",
                          {Value::entry(Value::uint32(7), Value::string("x")),
                           Value::entry(Value::uint32(8), Value::string("y"))}),
             Value::array("{dv}",
                          {Value::entry(Value::real(std::nan("")),
                                        Value::variant(Value::string("n"))),
                           Value::entry(Value::real(2.5),
                                        Value::variant(Value::string("p")))}),
             Value::structure({Value::string("s"), Value::int16(3)}),
             Value::array("s", {})});
    start("tiny.dbus.session():call({dest = 'a.b', path = '/a', interface = "
          "'a.b', member = 'Dict'}, function(r)\n"
          "  tiny.log('d=' .. show(r.values))\n"
          "end)\n");
    ASSERT_TRUE(wait("d="));
    EXPECT_TRUE(logged("d={1={7='x',8='y'},2={2.5='p'},3={1='s',2=3},4={}}"));
}

TEST_F(DbusPluginTest, a_call_sends_the_values_as_the_signature_says)
{
    session.answer("Set", {});
    start("local bus = tiny.dbus.session()\n"
          "bus:call({dest = 'a.b', path = '/a', interface = 'a.b', member = "
          "'Set', signature = 'sia{sv}(iy)ayobd', args = {'x', 5, {k = "
          "tiny.dbus.variant('s', 'v')}, {-1, 2}, 'ab', '/p', true, 0.5}}, "
          "function(r) tiny.log('sent=' .. tostring(r.ok)) end)\n");
    ASSERT_TRUE(wait("sent=true"));
    const auto calls = session.sent_of("Set");
    ASSERT_EQ(calls.size(), 1u);
    const Message& call = calls.front();
    EXPECT_EQ(call.destination, "a.b");
    EXPECT_EQ(call.path, "/a");
    ASSERT_EQ(call.args.size(), 8u);
    EXPECT_EQ(call.args[0].as_string(), "x");
    EXPECT_EQ(call.args[1].signature(), "i");
    EXPECT_EQ(call.args[1].as_int(), 5);
    EXPECT_EQ(call.args[2].signature(), "a{sv}");
    EXPECT_EQ(call.args[2].lookup("k").as_string(), "v");
    EXPECT_EQ(call.args[3].signature(), "(iy)");
    EXPECT_EQ(call.args[3].at(0).as_int(), -1);
    EXPECT_EQ(call.args[4].as_bytes(), "ab");
    EXPECT_EQ(call.args[5].signature(), "o");
    EXPECT_TRUE(call.args[6].as_bool());
    EXPECT_EQ(call.args[7].as_real(), 0.5);
}

TEST_F(DbusPluginTest, an_empty_array_and_a_variant_keep_their_types)
{
    session.answer("Set", {});
    start("tiny.dbus.session():call({dest = 'a.b', path = '/a', interface = "
          "'a.b', member = 'Set', signature = 'asa{sa{sv}}v', args = {{}, {}, "
          "tiny.dbus.variant('a(ss)', {{'a', 'b'}})}}, function() end)\n");
    settle();
    const auto calls = session.sent_of("Set");
    ASSERT_EQ(calls.size(), 1u);
    EXPECT_EQ(calls.front().args[0].signature(), "as");
    EXPECT_EQ(calls.front().args[1].signature(), "a{sa{sv}}");
    EXPECT_EQ(calls.front().args[2].unwrapped().signature(), "a(ss)");
}

TEST_F(DbusPluginTest, a_call_with_wrong_arguments_is_an_error_of_the_plugin)
{
    start("local bus = tiny.dbus.session()\n"
          "local function try(spec)\n"
          "  spec.dest = spec.dest or 'a.b'\n"
          "  spec.path = spec.path or '/a'\n"
          "  spec.interface = spec.interface or 'a.b'\n"
          "  spec.member = spec.member or 'Do'\n"
          "  local ok, err = pcall(function() bus:call(spec, function() end) "
          "end)\n"
          "  tiny.log('E', tostring(ok), tostring(err):gsub('^.-:%d+: ', ''))\n"
          "end\n"
          "try({dest = 'not a name'})\n"
          "try({path = 'a'})\n"
          "try({interface = 'x'})\n"
          "try({member = '1'})\n"
          "try({signature = 'i', args = {'x'}})\n"
          "try({signature = 'y', args = {300}})\n"
          "try({signature = 'u', args = {-1}})\n"
          "try({signature = 'i', args = {1.5}})\n"
          "try({signature = 'ii', args = {1}})\n"
          "try({signature = 'a{vs}', args = {{}}})\n"
          "try({signature = 'h', args = {1}})\n"
          "try({signature = 'v', args = {5}})\n"
          "try({signature = 's', args = {5}})\n"
          "try({signature = 'o', args = {'bad'}})\n"
          "try({signature = '(', args = {}})\n"
          "try({signature = 's'})\n"
          "try({member = 5})\n");
    EXPECT_TRUE(logged("E false dest is not a valid name on the bus"));
    EXPECT_TRUE(logged("E false path is not a valid path of an object"));
    EXPECT_TRUE(logged("E false interface is not a valid name of an "
                       "interface"));
    EXPECT_TRUE(logged("E false member is not a valid name of a method"));
    EXPECT_TRUE(logged("E false args: value 1: expected a number"));
    EXPECT_TRUE(logged("E false args: value 1: the number is out of the "
                       "range"));
    EXPECT_TRUE(logged("E false args: value 1: expected a whole number"));
    EXPECT_TRUE(logged("E false args: the signature has 2 values, the table "
                       "1"));
    EXPECT_TRUE(logged("E false args: the signature is not valid"));
    EXPECT_TRUE(logged("E false args: value 1: expected a variant"));
    EXPECT_TRUE(logged("E false args: value 1: expected a text"));
    EXPECT_TRUE(logged("E false args: value 1: not a valid path of an "
                       "object"));
    EXPECT_TRUE(logged("E false args: the arguments are a table"));
    EXPECT_TRUE(logged("E false member must be a text"));
    EXPECT_TRUE(session.sent_of("Do").empty());
}

TEST_F(DbusPluginTest, a_value_that_is_nested_too_deep_is_refused)
{
    std::string deep(40, 'a');
    deep += "y";
    const std::string lua =
            "local bus = tiny.dbus.session()\n"
            "local v = 'x'\n"
            "for i = 1, 40 do v = {v} end\n"
            "local ok, err = pcall(function() bus:call({dest = "
            "'a.b', path = '/a', interface = 'a.b', member = 'Do', "
            "signature = '" +
            deep +
            "', args = {v}}, function() end) end)\n"
            "tiny.log('deep=' .. tostring(ok))\n";
    start(lua);
    EXPECT_TRUE(logged("deep=false"));
    EXPECT_TRUE(session.sent_of("Do").empty());
}

TEST_F(DbusPluginTest, a_failed_call_tells_the_error_and_its_text)
{
    session.fail("Do", "a.b.Error", "it did not work");
    start("tiny.dbus.session():call({dest = 'a.b', path = '/a', interface = "
          "'a.b', member = 'Do'}, function(r)\n"
          "  tiny.log('ok=' .. tostring(r.ok), r.error, r.message, "
          "tostring(r.values))\n"
          "end)\n");
    ASSERT_TRUE(wait("ok=false"));
    EXPECT_TRUE(logged("ok=false a.b.Error it did not work nil"));
}

TEST_F(DbusPluginTest, a_call_that_nobody_answers_times_out)
{
    session.ignore("Do");
    start("tiny.dbus.session():call({dest = 'a.b', path = '/a', interface = "
          "'a.b', member = 'Do', timeout = 50}, function(r)\n"
          "  tiny.log('late', tostring(r.ok), r.error)\n"
          "end)\n");
    ASSERT_TRUE(wait("late false org.freedesktop.DBus.Error.NoReply"));
}

TEST_F(DbusPluginTest, a_property_is_read_with_its_value)
{
    session.on("Get", [](const Message& call) -> std::optional<Message> {
        return Message::reply_to(
                call,
                {Value::variant(Value::string(call.arg(0).as_string() + "." +
                                              call.arg(1).as_string()))});
    });
    start("tiny.dbus.session():get_property('a.b', '/a', 'a.Player', "
          "'Volume', function(r)\n"
          "  tiny.log('value=' .. tostring(r.value), tostring(r.ok))\n"
          "end)\n");
    ASSERT_TRUE(wait("value="));
    EXPECT_TRUE(logged("value=a.Player.Volume true"));
    const auto calls = session.sent_of("Get");
    ASSERT_EQ(calls.size(), 1u);
    EXPECT_EQ(calls.front().interface, "org.freedesktop.DBus.Properties");
    EXPECT_EQ(calls.front().path, "/a");
}

TEST_F(DbusPluginTest, a_property_that_is_not_there_is_an_error)
{
    session.fail("Get", "a.b.UnknownProperty", "no such property");
    start("tiny.dbus.session():get_property('a.b', '/a', 'a.Player', 'X', "
          "function(r)\n"
          "  tiny.log('ok=' .. tostring(r.ok), r.error, tostring(r.value))\n"
          "end)\n");
    ASSERT_TRUE(wait("ok=false"));
    EXPECT_TRUE(logged("ok=false a.b.UnknownProperty nil"));
}

TEST_F(DbusPluginTest, a_signal_goes_to_the_function_until_it_is_cancelled)
{
    start("local bus = tiny.dbus.session()\n"
          "local handle\n"
          "handle = bus:subscribe({interface = 'a.b', member = 'Changed'}, "
          "function(s)\n"
          "  tiny.log('sig', s.sender, s.path, s.member, show(s.values))\n"
          "  if s.values[1] == 'last' then handle:cancel() end\n"
          "end)\n");
    settle();
    session.signal(":1.5", "/x", "a.b", "Changed", {Value::string("first")});
    session.signal(":1.5", "/x", "a.b", "Other", {Value::string("no")});
    session.signal(":1.5", "/x", "a.b", "Changed", {Value::string("last")});
    session.signal(":1.5", "/x", "a.b", "Changed", {Value::string("never")});
    EXPECT_TRUE(logged("sig :1.5 /x Changed {1='first'}"));
    EXPECT_TRUE(logged("sig :1.5 /x Changed {1='last'}"));
    EXPECT_FALSE(logged("never"));
    EXPECT_FALSE(logged("'no'"));
    EXPECT_FALSE(session.sent_of("RemoveMatch").empty());
}

TEST_F(DbusPluginTest, a_signal_of_a_name_is_taken_from_its_owner_only)
{
    start("tiny.dbus.session():subscribe({sender = 'a.player', interface = "
          "'a.b'}, function(s) tiny.log('sig', s.sender) end)\n");
    session.set_owner("a.player", ":1.9");
    settle();
    session.signal(":1.66", "/x", "a.b", "Changed");
    EXPECT_FALSE(logged("sig"));
    session.signal(":1.9", "/x", "a.b", "Changed");
    EXPECT_TRUE(logged("sig :1.9"));
}

TEST_F(DbusPluginTest, a_signal_that_asks_for_everything_is_an_error)
{
    start("local bus = tiny.dbus.session()\n"
          "local function try(spec)\n"
          "  local ok, err = pcall(function() bus:subscribe(spec, function() "
          "end) end)\n"
          "  tiny.log('S', tostring(ok), (tostring(err):gsub('^.-:%d+: ', "
          "'')))\n"
          "end\n"
          "try({member = 'Changed'})\n"
          "try({interface = 'x'})\n"
          "try({sender = 'bad name'})\n"
          "try({interface = 'a.b', member = 'a b'})\n");
    EXPECT_TRUE(logged("S false a signal is asked for by its sender, path or "
                       "interface"));
    EXPECT_TRUE(logged("S false a name of the signal is not valid"));
    EXPECT_EQ(session.sent_of("AddMatch").size(), 0u);
}

TEST_F(DbusPluginTest, an_object_answers_now_or_later_or_with_an_error)
{
    start("local bus = tiny.dbus.system()\n"
          "bus:export('/agent', function(req)\n"
          "  tiny.log('got', req.member, show(req.values), req.sender, "
          "req.path)\n"
          "  if req.member == 'Now' then req:reply('s', {'done'})\n"
          "  elseif req.member == 'Bad' then req:fail('a.b.Error', 'no way')\n"
          "  elseif req.member == 'Boom' then error('boom')\n"
          "  elseif req.member == 'Twice' then\n"
          "    req:reply()\n"
          "    tiny.log('second', tostring(req:reply('s', {'again'})))\n"
          "  elseif req.member == 'Later' then\n"
          "    tiny.after(20, function() req:reply('u', {7}) end)\n"
          "  end\n"
          "end)\n");
    settle();
    const Message now =
            system.call(":1.3", "/agent", "a.b", "Now", {Value::string("x")})
                    .value_or(Message());
    EXPECT_EQ(now.type, Message::Type::Return);
    EXPECT_EQ(now.arg(0).as_string(), "done");
    EXPECT_EQ(now.destination, ":1.3");
    EXPECT_TRUE(logged("got Now {1='x'} :1.3 /agent"));

    const Message bad =
            system.call(":1.3", "/agent", "a.b", "Bad").value_or(Message());
    EXPECT_EQ(bad.error_name, "a.b.Error");
    EXPECT_EQ(bad.error_text(), "no way");

    const Message boom =
            system.call(":1.3", "/agent", "a.b", "Boom").value_or(Message());
    EXPECT_EQ(boom.error_name, tiny::dbus::error::failed);

    const Message twice =
            system.call(":1.3", "/agent", "a.b", "Twice").value_or(Message());
    EXPECT_EQ(twice.type, Message::Type::Return);
    EXPECT_TRUE(logged("second false"));

    EXPECT_FALSE(system.call(":1.3", "/agent", "a.b", "Later").has_value());
    EXPECT_TRUE(loop.run_until([&] {
        pump();
        return std::any_of(system.sent.begin(), system.sent.end(),
                           [](const Message& m) {
                               return m.type == Message::Type::Return &&
                                      m.arg(0).as_uint() == 7;
                           });
    }));
    const Message other =
            system.call(":1.3", "/other", "a.b", "Now").value_or(Message());
    EXPECT_EQ(other.error_name, tiny::dbus::error::unknown_object);
}

TEST_F(DbusPluginTest, a_call_that_wants_no_answer_is_given_to_the_plugin)
{
    start("tiny.dbus.system():export('/agent', function(req)\n"
          "  tiny.log('quiet', req.member, tostring(req:reply()))\n"
          "end)\n");
    settle();
    Message call = Message::call(FakeDaemon::own_name, "/agent", "a.b", "Do");
    call.sender = ":1.3";
    call.serial = 77;
    call.no_reply = true;
    const size_t before = system.sent.size();
    system.deliver(call);
    EXPECT_TRUE(logged("quiet Do false"));
    EXPECT_EQ(system.sent.size(), before);
}

TEST_F(DbusPluginTest, an_object_can_be_given_back_and_replaced)
{
    start("local bus = tiny.dbus.system()\n"
          "local first = bus:export('/agent', function(req)\n"
          "  req:reply('s', {'first'})\n"
          "end)\n"
          "local second = bus:export('/agent', function(req)\n"
          "  req:reply('s', {'second'})\n"
          "end)\n"
          "first:cancel()\n"
          "tiny.log('kept')\n");
    EXPECT_TRUE(logged("kept"));
    settle();
    const Message reply =
            system.call(":1.3", "/agent", "a.b", "Do").value_or(Message());
    EXPECT_EQ(reply.arg(0).as_string(), "second"); // not removed by `first`
}

TEST_F(DbusPluginTest, an_object_that_is_cancelled_is_gone)
{
    start("local h = tiny.dbus.system():export('/agent', function(req) "
          "req:reply() end)\n"
          "h:cancel()\n"
          "h:cancel()\n");
    settle();
    const Message reply =
            system.call(":1.3", "/agent", "a.b", "Do").value_or(Message());
    EXPECT_EQ(reply.error_name, tiny::dbus::error::unknown_object);
}

TEST_F(DbusPluginTest, a_plugin_that_never_answers_does_not_fill_the_memory)
{
    start("tiny.dbus.system():export('/agent', function(req) end)\n");
    settle();
    for (int i = 0; i < 32; ++i) {
        EXPECT_FALSE(system.call(":1.3", "/agent", "a.b", "Do").has_value());
    }
    const Message more =
            system.call(":1.3", "/agent", "a.b", "Do").value_or(Message());
    EXPECT_EQ(more.error_name, tiny::dbus::error::limits);
}

TEST_F(DbusPluginTest, the_calls_that_wait_are_limited)
{
    session.ignore("Never");
    start("local bus = tiny.dbus.session()\n"
          "local refused = 0\n"
          "for i = 1, 300 do\n"
          "  local ok = pcall(function()\n"
          "    bus:call({dest = 'a.b', path = '/a', interface = 'a.b', member "
          "= 'Never'}, function() end)\n"
          "  end)\n"
          "  if not ok then refused = refused + 1 end\n"
          "end\n"
          "tiny.log('refused=' .. refused)\n");
    EXPECT_TRUE(logged("refused=44"));
}

TEST_F(DbusPluginTest, what_a_plugin_started_ends_with_the_plugin)
{
    session.ignore("Never");
    start("local bus = tiny.dbus.session()\n"
          "bus:call({dest = 'a.b', path = '/a', interface = 'a.b', member = "
          "'Never'}, function() tiny.log('late call') end)\n"
          "bus:subscribe({interface = 'a.b'}, function() tiny.log('late "
          "signal') end)\n"
          "tiny.dbus.system():export('/agent', function(req) tiny.log('late "
          "object') end)\n");
    settle();
    host->stop();
    settle();
    session.signal(":1.5", "/x", "a.b", "Changed");
    system.call(":1.3", "/agent", "a.b", "Do");
    EXPECT_FALSE(logged("late"));
    EXPECT_FALSE(session.sent_of("RemoveMatch").empty());
}

TEST_F(DbusPluginTest, the_plugins_share_a_bus_and_it_goes_with_the_last)
{
    tree.add("one", "tiny.dbus.session():call({dest = 'a.b', path = '/a', "
                    "interface = 'a.b', member = 'Do'}, function() end)\n");
    tree.add("two", "tiny.dbus.session():call({dest = 'a.b', path = '/a', "
                    "interface = 'a.b', member = 'Do'}, function() end)\n");
    host = std::make_unique<PluginHost>(services);
    host->apply(tree.find(), config);
    settle();
    EXPECT_EQ(connects, 1);
    EXPECT_EQ(session.sent_of("Do").size(), 2u);
    EXPECT_TRUE(session.has_connection());
    host->stop();
    settle();
    EXPECT_FALSE(session.has_connection());
}

TEST_F(DbusPluginTest,
       a_lost_bus_ends_the_calls_and_a_new_one_is_made_on_asking)
{
    session.ignore("Do");
    start("local bus = tiny.dbus.session()\n"
          "bus:call({dest = 'a.b', path = '/a', interface = 'a.b', member = "
          "'Do'}, function(r) tiny.log('lost', tostring(r.ok), r.error) end)\n"
          "tiny.every(100, function()\n"
          "  local again = tiny.dbus.session()\n"
          "  again:call({dest = 'a.b', path = '/a', interface = 'a.b', member "
          "= 'Back'}, function(r) tiny.log('back', tostring(r.ok)) end)\n"
          "end)\n");
    settle();
    EXPECT_EQ(connects, 1);
    session.close();
    ASSERT_TRUE(wait("lost false org.freedesktop.DBus.Error.Disconnected"));
    session_again.answer("Back", {});
    ASSERT_TRUE(wait("back true"));
    EXPECT_EQ(connects, 2);
}

TEST_F(DbusPluginTest, every_call_that_waits_is_told_when_the_bus_is_lost)
{
    // the first function asks for a bus again, as a plugin that reconnects
    // does: the other calls are told later, from the loop, and not forgotten
    session.ignore("Do");
    session.ignore("Get");
    start("local bus = tiny.dbus.session()\n"
          "for i = 1, 2 do\n"
          "  bus:call({dest = 'a.b', path = '/a', interface = 'a.b', member = "
          "'Do'}, function(r)\n"
          "    tiny.log('lost' .. i, r.error)\n"
          "    tiny.dbus.session()\n"
          "  end)\n"
          "end\n"
          "bus:get_property('a.b', '/a', 'a.b', 'X', function(r)\n"
          "  tiny.log('lost-property', tostring(r.ok), tostring(r.value), "
          "r.error)\n"
          "end)\n");
    settle();
    session.close();
    EXPECT_TRUE(logged("lost1 org.freedesktop.DBus.Error.Disconnected"));
    EXPECT_FALSE(logged("lost2")); // not from inside of the function of lost1
    settle();
    EXPECT_TRUE(logged("lost2 org.freedesktop.DBus.Error.Disconnected"));
    EXPECT_TRUE(logged("lost-property false nil "
                       "org.freedesktop.DBus.Error.Disconnected"));
    EXPECT_EQ(connects, 2);
}

TEST_F(DbusPluginTest, a_call_that_waits_for_the_loss_is_not_told_after_the_end)
{
    session.ignore("Do");
    start("local bus = tiny.dbus.session()\n"
          "for i = 1, 2 do\n"
          "  bus:call({dest = 'a.b', path = '/a', interface = 'a.b', member = "
          "'Do'}, function(r)\n"
          "    tiny.log('lost' .. i)\n"
          "    tiny.dbus.session()\n"
          "  end)\n"
          "end\n");
    settle();
    session.close();
    EXPECT_TRUE(logged("lost1"));
    host->stop(); // before the second one is told
    settle();
    EXPECT_FALSE(logged("lost2"));
}

TEST_F(DbusPluginTest, a_lost_bus_takes_no_signals_and_no_objects)
{
    start("local bus = tiny.dbus.session()\n"
          "tiny.after(200, function()\n"
          "  local a = pcall(function() bus:subscribe({interface = 'a.b'}, "
          "function() end) end)\n"
          "  local b = pcall(function() bus:export('/agent', function() end) "
          "end)\n"
          "  tiny.log('after the loss', tostring(a), tostring(b))\n"
          "end)\n");
    session.close();
    ASSERT_TRUE(wait("after the loss false false"));
}

TEST_F(DbusPluginTest, the_plugins_do_not_take_the_objects_of_each_other)
{
    const auto plugin = [](const std::string& name) {
        return "local ok = pcall(function()\n"
               "  tiny.dbus.system():export('/agent', function(req)\n"
               "    req:reply('s', {'" +
               name +
               "'})\n"
               "  end)\n"
               "end)\n"
               "tiny.log('export " +
               name + " ' .. tostring(ok))\n";
    };
    tree.add("one", plugin("one"));
    tree.add("two", plugin("two"));
    host = std::make_unique<PluginHost>(services);
    host->apply(tree.find(), config);
    settle();
    const bool one = logged("export one true");
    const bool two = logged("export two true");
    EXPECT_NE(one, two); // the first one has it, the other one is refused
    EXPECT_TRUE(logged(one ? "export two false" : "export one false"));
    const Message reply =
            system.call(":1.3", "/agent", "a.b", "Do").value_or(Message());
    EXPECT_EQ(reply.arg(0).as_string(), one ? "one" : "two");
}

TEST_F(DbusPluginTest, the_signals_and_the_objects_are_limited)
{
    start("local bus = tiny.dbus.system()\n"
          "local signals, objects = 0, 0\n"
          "for i = 1, 70 do\n"
          "  if pcall(function() bus:subscribe({interface = 'a.b', member = "
          "'M' .. i}, function() end) end) then signals = signals + 1 end\n"
          "end\n"
          "for i = 1, 20 do\n"
          "  if pcall(function() bus:export('/o' .. i, function() end) end) "
          "then objects = objects + 1 end\n"
          "end\n"
          "tiny.log('limits ' .. signals .. ' ' .. objects)\n");
    EXPECT_TRUE(logged("limits 64 16"));
}

TEST_F(DbusPluginTest,
       wrong_arguments_of_a_property_and_of_an_answer_are_errors)
{
    start("local bus = tiny.dbus.system()\n"
          "local function try(label, fn)\n"
          "  local ok, err = pcall(fn)\n"
          "  tiny.log('W', label, tostring(ok), (tostring(err):gsub('^.-:%d+: "
          "', '')))\n"
          "end\n"
          "try('names', function() bus:get_property('a.b', '/a', 'bad', 'X', "
          "function() end) end)\n"
          "try('empty', function() bus:get_property('a.b', '/a', 'a.b', '', "
          "function() end) end)\n"
          "try('text', function() bus:get_property('a.b', '/a', 5, 'X', "
          "function() end) end)\n"
          "try('function', function() bus:get_property('a.b', '/a', 'a.b', "
          "'X') end)\n"
          "bus:export('/agent', function(req)\n"
          "  try('error', function() req:fail('bad name', 'x') end)\n"
          "  try('signature', function() req:reply(5) end)\n"
          "  req:reply()\n"
          "end)\n");
    settle();
    ASSERT_TRUE(system.call(":1.3", "/agent", "a.b", "Do").has_value());
    EXPECT_TRUE(logged("W names false interface is not a valid name of an "
                       "interface"));
    EXPECT_TRUE(logged("W empty false the name of the property is empty"));
    EXPECT_TRUE(logged("W text false the destination, the path, the "
                       "interface and the name of the property are texts"));
    EXPECT_TRUE(logged("W function false the last argument is a function"));
    EXPECT_TRUE(logged("W error false not a valid name of an error"));
    EXPECT_TRUE(logged("W signature false the signature is a text"));
}

TEST_F(DbusPluginTest, a_call_after_the_loss_of_the_bus_fails_at_once)
{
    start("local bus = tiny.dbus.session()\n"
          "tiny.after(50, function()\n"
          "  bus:call({dest = 'a.b', path = '/a', interface = 'a.b', member = "
          "'Do'}, function(r) tiny.log('closed', tostring(r.ok), r.error) "
          "end)\n"
          "  tiny.log('asked')\n"
          "end)\n");
    settle();
    session.close();
    ASSERT_TRUE(wait("closed false org.freedesktop.DBus.Error.Disconnected"));
    // told after the call that asked, not inside of it
    const auto asked = std::find_if(lines.begin(), lines.end(), [](auto& l) {
        return l.find("asked") != std::string::npos;
    });
    const auto closed = std::find_if(lines.begin(), lines.end(), [](auto& l) {
        return l.find("closed") != std::string::npos;
    });
    EXPECT_LT(asked, closed);
}

TEST_F(DbusPluginTest, a_function_that_fails_is_logged_and_the_plugin_goes_on)
{
    session.answer("Do", {});
    start("local bus = tiny.dbus.session()\n"
          "bus:call({dest = 'a.b', path = '/a', interface = 'a.b', member = "
          "'Do'}, function() error('wrong') end)\n"
          "bus:subscribe({interface = 'a.b'}, function() tiny.log('signal') "
          "end)\n");
    ASSERT_TRUE(loop.run_until([&] {
        pump();
        return logged("wrong");
    }));
    session.signal(":1.5", "/x", "a.b", "Changed");
    EXPECT_TRUE(logged("signal"));
}

TEST_F(DbusPluginTest, a_variant_is_a_value_of_a_type_and_nothing_else)
{
    start("local v = tiny.dbus.variant('s', 'x')\n"
          "tiny.log('v=' .. v.signature .. ' ' .. v.value)\n"
          "tiny.log('bad=' .. tostring(pcall(tiny.dbus.variant, 5, 'x')))\n"
          "tiny.log('fake=' .. tostring(pcall(function()\n"
          "  tiny.dbus.session():call({dest = 'a.b', path = '/a', interface = "
          "'a.b', member = 'Do', signature = 'v', args = "
          "{{signature = 's', value = 'x'}}}, function() end)\n"
          "end)))\n");
    EXPECT_TRUE(logged("v=s x"));
    EXPECT_TRUE(logged("bad=false"));
    EXPECT_TRUE(logged("fake=false")); // a table that only looks like one
}

#ifdef TINY_HAVE_DBUS

// The same plugin is both sides: it calls its own object over a real daemon,
// so the values go over the wire and back.
TEST_F(DbusPluginTest, the_values_of_a_plugin_go_over_a_real_bus_and_back)
{
    PrivateBus daemon;
    if (!daemon.running()) {
        GTEST_SKIP() << "no dbus-daemon: " << daemon.problem();
    }
    services.connect_bus = [&](BusType,
                               std::string& error) -> std::unique_ptr<Bus> {
        auto transport = tiny::dbus::open_transport(
                daemon.address(), loop.timers, loop.watches, &error);
        return transport ? std::make_unique<Bus>(std::move(transport),
                                                 loop.timers)
                         : nullptr;
    };
    start("local bus = tiny.dbus.session()\n"
          "bus:export('/echo', function(req)\n"
          "  tiny.log('seen=' .. show(req.values))\n"
          "  req:reply('s', {'back'})\n"
          "end)\n"
          "bus:call({dest = 'org.freedesktop.DBus', path = "
          "'/org/freedesktop/DBus', interface = 'org.freedesktop.DBus', "
          "member = 'ListNames'}, function(r)\n"
          "  for _, name in ipairs(r.values[1]) do\n"
          "    if name:sub(1, 1) == ':' then\n"
          "      bus:call({dest = name, path = '/echo', interface = 'a.b', "
          "member = 'Echo', signature = 'sa{sv}(yx)ayd', args = {'příliš', "
          "{n = tiny.dbus.variant('u', 7), t = tiny.dbus.variant('as', "
          "{'x', 'y'})}, {255, -5000000000}, 'by', 0.25}}, function(e)\n"
          "        tiny.log('echo=' .. tostring(e.ok), show(e.values or "
          "e.message))\n"
          "      end)\n"
          "    end\n"
          "  end\n"
          "end)\n");
    ASSERT_TRUE(loop.run_until([&] { return logged("echo="); }, 5s));
    EXPECT_TRUE(logged("echo=true {1='back'}"));
    EXPECT_TRUE(logged("seen={1='příliš',2={n=7,t={1='x',2='y'}},"
                       "3={1=255,2=-5000000000},4='by',5=0.25}"));
}

#endif // TINY_HAVE_DBUS

} // namespace

#endif // TINY_HAVE_LUA
