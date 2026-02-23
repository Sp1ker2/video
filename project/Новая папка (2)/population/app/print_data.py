import asyncio

from sqlalchemy import text

from app.database import Database

QUERY = text("""
WITH ranked AS (
    SELECT region, name, population,
        SUM(population) OVER (PARTITION BY region) as total_population,
        ROW_NUMBER() OVER (PARTITION BY region ORDER BY population DESC) as rank_max,
        ROW_NUMBER() OVER (PARTITION BY region ORDER BY population ASC) as rank_min
    FROM countries
)
SELECT region, total_population,
    MAX(CASE WHEN rank_max = 1 THEN name END) as largest_country,
    MAX(CASE WHEN rank_max = 1 THEN population END) as largest_population,
    MAX(CASE WHEN rank_min = 1 THEN name END) as smallest_country,
    MAX(CASE WHEN rank_min = 1 THEN population END) as smallest_population
FROM ranked
GROUP BY region, total_population
ORDER BY total_population DESC
""")


class DataPrinter:
    def __init__(self, database: Database):
        self.database = database

    async def run(self):
        async with self.database.get_session() as session:
            result = await session.execute(QUERY)
            rows = result.fetchall()

        for row in rows:
            region, total_pop, largest, largest_pop, smallest, smallest_pop = row
            print(f"{region}:")
            print(f"  Total population: {total_pop:,}")
            print(f"  Largest country: {largest}")
            print(f"  Largest country population: {largest_pop:,}")
            print(f"  Smallest country: {smallest}")
            print(f"  Smallest country population: {smallest_pop:,}")


async def main():
    db = Database()
    try:
        printer = DataPrinter(db)
        await printer.run()
    finally:
        await db.close()


if __name__ == "__main__":
    asyncio.run(main())
