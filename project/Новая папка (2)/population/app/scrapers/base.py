import abc
from dataclasses import dataclass

import aiohttp


@dataclass
class CountryData:
    name: str
    population: int
    region: str


class BaseScraper(abc.ABC):
    async def fetch_html(self, url: str) -> str:
        headers = {"User-Agent": "PopulationDataBot/1.0 (educational project)"}
        async with aiohttp.ClientSession(headers=headers) as session:
            async with session.get(url) as resp:
                resp.raise_for_status()
                return await resp.text()

    async def fetch_json(self, url: str):
        headers = {"User-Agent": "PopulationDataBot/1.0 (educational project)"}
        async with aiohttp.ClientSession(headers=headers) as session:
            async with session.get(url) as resp:
                resp.raise_for_status()
                return await resp.json()

    @abc.abstractmethod
    async def scrape(self) -> list[CountryData]:
        ...
