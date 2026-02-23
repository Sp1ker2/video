import asyncio

from app.config import DATA_SOURCE
from app.database import Database
from app.models import Country
from app.scrapers import get_scraper


class DataLoader:
    def __init__(self, database: Database, scraper):
        self.database = database
        self.scraper = scraper

    async def run(self):
        await self.database.drop_tables()
        await self.database.create_tables()

        countries = await self.scraper.scrape()
        print(f"Scraped {len(countries)} countries from '{DATA_SOURCE}'")

        async with self.database.get_session() as session:
            async with session.begin():
                for c in countries:
                    session.add(Country(name=c.name, population=c.population, region=c.region))

        print(f"Inserted {len(countries)} countries into database")


async def main():
    db = Database()
    scraper = get_scraper(DATA_SOURCE)
    loader = DataLoader(db, scraper)
    try:
        await loader.run()
    finally:
        await db.close()


if __name__ == "__main__":
    asyncio.run(main())
