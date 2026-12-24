#include "ai.h"
#include "stocks.h"
#include "population.h"

#include "modules/Items.h"
#include "modules/Materials.h"

#include "df/building_farmplotst.h"
#include "df/creature_raw.h"
#include "df/inorganic_raw.h"
#include "df/item_armorst.h"
#include "df/item_slabst.h"
#include "df/manager_order.h"
#include "df/manager_order_template.h"
#include "df/matter_state.h"
//#include "df/plotinfo.h"
#include "df/world.h"

REQUIRE_GLOBAL(cur_year);
REQUIRE_GLOBAL(cur_year_tick);
REQUIRE_GLOBAL(plotinfo);
REQUIRE_GLOBAL(world);

#undef ENUM_ITEM
#undef END_ENUM





Stocks::Stocks(AI & ai) :
    ai(ai),
    count_free(),
    count_total(),
    count_subtype(),
    act_reason(),
    ingots(),
    onupdate_handle(nullptr),
    updating(),
    updating_count(),
    lastupdating(0),
    farmplots(),
    seeds(),
    plants(),
    last_unforbidall_year(*cur_year),
    last_managerstall(*cur_year_tick / 28 / 1200),
    last_managerorder(job_type::NONE),
    updating_seeds(false),
    updating_plants(false),
    updating_corpses(false),
    updating_slabs(false),
    updating_ingots(false),
    updating_farmplots(),
    last_treelist([&ai](df::coord a, df::coord b) -> bool
    {
        df::coord fe = ai.fort_entrance_pos();
        int16_t ascore = (a.x - fe.x) * (a.x - fe.x) + (a.y - fe.y) * (a.y - fe.y) + (a.z - fe.z) * (a.z - fe.z) * 16;
        int16_t bscore = (b.x - fe.x) * (b.x - fe.x) + (b.y - fe.y) * (b.y - fe.y) + (b.z - fe.z) * (b.z - fe.z) * 16;
        if (ascore < bscore)
            return true;
        if (ascore > bscore)
            return false;
        return a < b;
    }),
    last_cutpos(),
    cut_wait_counter(0),
    last_warn_food_year(-1),
    drink_plants(),
    drink_fruits(),
    thread_plants(),
    mill_plants(),
    bag_plants(),
    dye_plants(),
    slurry_plants(),
    grow_plants(),
    milk_creatures(),
    clay_stones(),
    raw_coke(),
    raw_coke_inv(),
    metal_pref(),
    simple_metal_ores(),
    complained_about_no_plants(),
    cant_pickaxe(false)
{
    last_cutpos.clear();
}

Stocks::~Stocks()
{
}

void Stocks::reset()
{
    updating.clear();
    lastupdating = 0;
    count_free.clear();
    count_total.clear();
    count_subtype.clear();
    act_reason.clear();
    farmplots.clear();
    seeds.clear();
    plants.clear();
}

command_result Stocks::startup(color_ostream & out)
{
    update_kitchen(out);
    update_plants(out);
    update_simple_metal_ores(out);
    plotinfo->stockpile.reserved_barrels = 5;
    return CR_OK;
}

command_result Stocks::onupdate_register(color_ostream &)
{
    reset();
    onupdate_handle = events.onupdate_register("df-ai stocks", 600, 30, [this](color_ostream & out) { update(out); });
    return CR_OK;
}

command_result Stocks::onupdate_unregister(color_ostream &)
{
    events.onupdate_unregister(onupdate_handle);
    return CR_OK;
}

std::string Stocks::status()
{
    std::ostringstream s;

    bool first = true;
    s << "need: ";
    for (auto it = Watch.Needed.begin(); it != Watch.Needed.end(); it++)
    {
        int32_t want = num_needed(it->first);
        int32_t have = count_free[it->first];

        if (have >= want)
            continue;

        if (first)
            first = false;
        else
            s << ", ";

        s << it->first;
    }

    first = true;
    s << "; use: ";
    for (auto it = Watch.WatchStock.begin(); it != Watch.WatchStock.end(); it++)
    {
        int32_t want = it->second;
        int32_t have = count_free[it->first];
        if (have <= want)
            continue;

        if (first)
            first = false;
        else
            s << ", ";

        s << it->first;
    }

    return s.str();
}

static std::string compact_newlines(std::string str)
{
    size_t pos = 0;
    while ((pos = str.find('\n', pos)) != std::string::npos)
    {
        if (pos == 0 || pos + 1 == str.size() || str.at(pos + 1) == '\n')
        {
            str.erase(pos);
        }
        else
        {
            pos++;
        }
    }

    return str;
}

void Stocks::report(std::ostream & out, bool html)
{
    auto compute_max = [](int32_t n) -> int32_t
    {
        int32_t max = 1;
        while (max <= n)
        {
            if (max * 2 > n)
            {
                return max * 2;
            }
            if (max * 5 > n)
            {
                return max * 5;
            }
            max *= 10;
        }
        return max;
    };

    if (html)
    {
        out << "<h2 id=\"Stocks_Need\">Need</h2><table><thead><tr><th colspan=\"2\">Item</th><th>Available</th><th>Minimum</th><th>Total</th><th></th><th>Status</th></tr></thead><tbody>";
    }
    else
    {
        out << "## Need\n";
    }
    for (auto n : Watch.Needed)
    {
        int32_t needed = num_needed(n.first);
        if (html)
        {
            if (count_subtype.count(n.first))
            {
                const auto & subtypes = count_subtype.at(n.first);
                df::item_type item_type = ENUM_ATTR(items_other_id, item, find_item_helper(n.first).oidx);
                size_t count = subtypes.size();
                for (auto subtype : subtypes)
                {
                    std::string name(ItemTypeInfo(item_type, subtype.first).toString());
                    int32_t max = compute_max(std::max(needed, subtype.second.first));
                    out << "<tr><th>" << n.first << "</th><td>" << name << "</td><td class=\"num\">" << subtype.second.first << "</td><td class=\"num\">" << needed << "</td><td class=\"num\">" << subtype.second.second << "</td><td><meter value=\"" << subtype.second.first << "\" low=\"" << (needed / 2) << "\" high=\"" << needed << "\" optimum=\"" << (needed + 1) << "\" max=\"" << max << "\"></meter></td>";
                    if (count)
                    {
                        out << "<td rowspan=\"" << count << "\"><i>" << html_escape(compact_newlines(act_reason[n.first].str())) << "</i></td>";
                        count = 0;
                    }
                    out << "</tr>";
                }
            }
            else
            {
                int32_t max = compute_max(std::max(needed, count_free[n.first]));
                out << "<tr><th>" << n.first << "</th><td>-</td><td class=\"num\">" << count_free[n.first] << "</td><td class=\"num\">" << needed << "</td><td class=\"num\">" << count_total[n.first] << "</td><td><meter value=\"" << count_free[n.first] << "\" low=\"" << (needed / 2) << "\" high=\"" << needed << "\" optimum=\"" << (needed + 1) << "\" max=\"" << max << "\"></meter></td><td><i>" << html_escape(compact_newlines(act_reason[n.first].str())) << "</i></td></tr>";
            }
        }
        else
        {
            out << "- " << n.first << ": " << count_free[n.first] << " / " << needed << "\n";
        }
    }

    if (html)
    {
        out << "</tbody></table><h2 id=\"Stocks_Watch\">Watch</h2><table><thead><tr><th>Item</th><th>Available</th><th>Maximum</th><th>Total</th><th></th><th>Status</th></tr></thead><tbody>";
    }
    else
    {
        out << "\n## Watch\n";
    }
    for (auto w : Watch.WatchStock)
    {
        if (html)
        {
            int32_t max = compute_max(std::max(w.second, count_free[w.first]));
            out << "<tr><th>" << w.first << "</th><td class=\"num\">" << count_free[w.first] << "</td><td>" << w.second << "</td><td class=\"num\">" << count_total[w.first] << "</td><td><meter value=\"" << count_free[w.first] << "\" low=\"" << w.second << "\" high=\"" << (w.second * 2) << "\" optimum=\"" << (w.second - 1) << "\" max=\"" << max << "\"></meter></td><td><i>" << html_escape(compact_newlines(act_reason[w.first].str())) << "</i></td></tr>";
        }
        else
        {
            out << "- " << w.first << ": " << count_free[w.first] << " / " << w.second << "\n";
        }
    }

    if (html)
    {
        out << "</tbody></table><h2 id=\"Stocks_Track\">Track</h2><table><thead><tr><th>Item</th><th>Available</th><th>Total</th></tr></thead><tbody>";
    }
    else
    {
        out << "\n## Track\n";
    }
    for (auto t : Watch.AlsoCount)
    {
        if (html)
        {
            out << "<tr><th>" << t << "</th><td class=\"num\">" << count_free[t] << "</td><td class=\"num\">" << count_total[t] << "</td></tr>";
        }
        else
        {
            out << "- " << t << ": " << count_free[t] << "\n";
        }
    }

    if (html)
    {
        out << "</tbody></table><h2 id=\"Stocks_Ingots\">Ingots</h2><table><thead><tr><th>Metal</th><th>Current</th><th>Potential</th></tr></thead><tbody>";
    }
    else
    {
        out << "\n## Ingots\n";
    }
    for (auto t : ingots)
    {
        df::inorganic_raw *mat = df::inorganic_raw::find(t.first);

        if (html)
        {
            std::ofstream discard;
            color_ostream_wrapper color_discard(discard);
            int32_t may_forge = may_forge_bars(color_discard, t.first, discard, 1, true) / 150;
            out << "<tr><th>" << html_escape(mat->material.state_name[matter_state::Solid]) << "</th><td class=\"num\">" << t.second << "</td><td class=\"num\">" << may_forge << "</td></tr>";
        }
        else
        {
            out << "- " << mat->material.state_name[matter_state::Solid] << ": " << t.second << "\n";
        }
    }

    if (html)
    {
        out << "</tbody></table><h2 id=\"Stocks_Plants\">Plants</h2><table><thead><tr><th>Plant</th><th>Gathered</th><th>Planted</th><th>Seeds</th></tr></thead><tbody>";
    }
    else
    {
        out << "\n## Plants\n";
    }
    std::map<int16_t, size_t> planted_seeds;
    for (auto bld : world->buildings.other[buildings_other_id::FARM_PLOT])
    {
        if (auto farm = virtual_cast<df::building_farmplotst>(bld))
        {
            for (auto i : farm->contained_items)
            {
                if (i->item->getType() == item_type::SEEDS)
                {
                    planted_seeds[i->item->getPlantID()]++;
                }
            }
        }
    }
    for (auto p : world->raws.plants.all)
    {
        if (!plants.count(p->index) && !seeds.count(p->index) && !planted_seeds.count(p->index))
        {
            continue;
        }

        size_t have_plants = plants.count(p->index) ? plants.at(p->index) : 0;
        size_t have_seeds = seeds.count(p->index) ? seeds.at(p->index) : 0;
        size_t have_planted_seeds = planted_seeds.count(p->index) ? planted_seeds.at(p->index) : 0;

        if (html)
        {
            out << "<tr><th>" << html_escape(DF2UTF(p->name_plural)) << "</th><td class=\"num\">" << have_plants << "</td><td class=\"num\">" << have_planted_seeds << "</td><td class=\"num\">" << have_seeds << "</td></tr>";
        }
        else
        {
            out << "- " << DF2UTF(p->name_plural) << ": " << have_plants << ", " << have_planted_seeds << " planted, " << have_seeds << " seeds\n";
        }
    }

    if (html)
    {
        out << "</tbody></table><h2 id=\"Stocks_Orders\">Orders</h2><table><thead><tr><th>Order</th><th>Remaining</th><th>Total</th><th></th></tr></thead><tbody>";
    }
    else
    {
        out << "\n## Orders\n";
    }
    for (auto mo : world->manager_orders)
    {
        if (html)
        {
            out << "<tr><th>" << html_escape(AI::describe_job(mo)) << "</th><td class=\"num\">" << mo->amount_left << "</td><td class=\"num\">" << mo->amount_total << "</td>";
            if (!mo->status.bits.validated && mo->amount_left == mo->amount_total)
            {
                out << "<td><progress max=\"" << mo->amount_total << "\"></progress></td></tr>";
            }
            else
            {
                out << "<td><progress max=\"" << mo->amount_total << "\" value=\"" << (mo->amount_total - mo->amount_left) << "\"></progress></td></tr>";
            }
        }
        else
        {
            out << "- ";
            out << stl_sprintf("% 4d /% 4d ", mo->amount_left, mo->amount_total);
            out << AI::describe_job(mo) << "\n";
        }
    }
    if (html)
    {
        out << "</tbody></table>";
    }
    else
    {
        out << "\n";
    }
}

static bool has_reaction_product(df::material *m, const std::string & product)
{
    for (auto it = m->reaction_product.id.begin(); it != m->reaction_product.id.end(); it++)
    {
        if (**it == product)
        {
            return true;
        }
    }
    return false;
}

void Stocks::update_kitchen(color_ostream &)
{
    std::ofstream unopened; // unopened file output stream = no output
    color_ostream_wrapper discard(unopened);
    Core::getInstance().runCommand(discard, "ban-cooking booze honey tallow seeds");
}

void Stocks::update_plants(color_ostream &)
{
    drink_plants.clear();
    drink_fruits.clear();
    thread_plants.clear();
    mill_plants.clear();
    bag_plants.clear();
    dye_plants.clear();
    slurry_plants.clear();
    grow_plants.clear();
    milk_creatures.clear();
    clay_stones.clear();
    for (int32_t i = 0; i < int32_t(world->raws.plants.all.size()); i++)
    {
        df::plant_raw *p = world->raws.plants.all[i];
        for (int16_t j = 0; j < int16_t(p->material.size()); j++)
        {
            df::material *m = p->material[j];
            if (has_reaction_product(m, "DRINK_MAT"))
            {
                if (m->flags.is_set(material_flags::STRUCTURAL_PLANT_MAT))
                {
                    drink_plants[i] = j + MaterialInfo::PLANT_BASE;
                }
                else
                {
                    drink_fruits[i] = j + MaterialInfo::PLANT_BASE;
                }
                break;
            }
        }
        assert(int32_t(i) == p->material_defs.idx[plant_material_def::basic_mat]);
        MaterialInfo basic(p->material_defs.type[plant_material_def::basic_mat], p->material_defs.idx[plant_material_def::basic_mat]);
        if (p->flags.is_set(plant_raw_flags::THREAD))
        {
            thread_plants[i] = basic.type;
        }
        if (p->flags.is_set(plant_raw_flags::MILL))
        {
            mill_plants[i] = basic.type;
            assert(int32_t(i) == p->material_defs.idx[plant_material_def::mill]);
            MaterialInfo mill(p->material_defs.type[plant_material_def::mill], p->material_defs.idx[plant_material_def::mill]);
            if (mill.material->flags.is_set(material_flags::IS_DYE))
            {
                dye_plants[i] = mill.type;
            }
        }
        if (has_reaction_product(basic.material, "BAG_ITEM"))
        {
            bag_plants[i] = basic.type;
        }
        if (has_reaction_product(basic.material, "PRESS_PAPER_MAT"))
        {
            slurry_plants[i] = basic.type;
        }
        if (p->flags.is_set(plant_raw_flags::SEED) && p->flags.is_set(plant_raw_flags::BIOME_SUBTERRANEAN_WATER))
        {
            grow_plants[i] = basic.type;
        }
    }
    for (int32_t i = 0; i < int32_t(world->raws.creatures.all.size()); i++)
    {
        df::creature_raw *c = world->raws.creatures.all[i];
        for (int16_t j = 0; j < int16_t(c->material.size()); j++)
        {
            df::material *m = c->material[j];
            if (has_reaction_product(m, "CHEESE_MAT"))
            {
                milk_creatures[i] = j + MaterialInfo::CREATURE_BASE;
                break;
            }
        }
    }
    for (int32_t i = 0; i < int32_t(world->raws.inorganics.size()); i++)
    {
        if (has_reaction_product(&world->raws.inorganics[i]->material, "FIRED_MAT"))
        {
            clay_stones.insert(i);
        }
    }
}

void Stocks::update_simple_metal_ores(color_ostream &)
{
    simple_metal_ores.clear();
    simple_metal_ores.resize(world->raws.inorganics.size());
    for (auto it = world->raws.inorganics.begin(); it != world->raws.inorganics.end(); it++)
    {
        const auto & bars = (*it)->metal_ore.mat_index;
        for (auto bar : bars)
        {
            simple_metal_ores.at(bar).insert(it - world->raws.inorganics.begin());
        }
    }
}

void Stocks::queue_slab(color_ostream & out, int32_t histfig_id)
{
    for (auto item : world->items.other[items_other_id::SLAB])
    {
        df::item_slabst *sl = virtual_cast<df::item_slabst>(item);
        if (sl->engraving_type == slab_engraving_type::Memorial && sl->topic == histfig_id)
        {
            return;
        }
    }

    df::manager_order_template tmpl;
    tmpl.job_type = job_type::EngraveSlab;
    tmpl.item_type = item_type::NONE;
    tmpl.item_subtype = -1;
    tmpl.mat_type = 0;
    tmpl.mat_index = -1;
    tmpl.hist_figure_id = histfig_id;
    add_manager_order(out, tmpl);
}

bool Stocks::need_more(stock_item::item type)
{
    int32_t want = Watch.Needed.count(type) ? num_needed(type) : Watch.WatchStock.count(type) ? Watch.WatchStock.at(type) : 10;

    return (count_free.count(type) ? count_free.at(type) : 0) < want;
}
